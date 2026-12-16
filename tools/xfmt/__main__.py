# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: the xfmt command line (csv-in/out, json-in/out, sqlite-in/out, geojson-in/out, vcard-in/out)
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt csv-in | csv-out | json-in | json-out | sqlite-in | sqlite-out | geojson-in | geojson-out | vcard-in | vcard-out   (run from the clone root)
# invoked_by: manual
"""Command line for tools.xfmt. Run from the clone root:

    python -m tools.xfmt csv-in  <source.csv> --table <NAME> --dest <folder>
                                 [--schema <schema.json>] [--overwrite] [--keep-staging]
    python -m tools.xfmt csv-out <table.dbf> <out.csv> [--original-names] [--keep-staging]
    python -m tools.xfmt json-in  <source.json|.ndjson> --table <NAME> --dest <folder>
                                  [--format JSON|NDJSON] [--schema <schema.json>]
                                  [--overwrite] [--keep-staging]
    python -m tools.xfmt json-out <table.dbf> <out.json|.ndjson> [--format JSON|NDJSON]
                                  [--original-names] [--keep-staging]
    python -m tools.xfmt sqlite-in  <db.sqlite> --source-table <t> --table <NAME> --dest <folder>
                                    [--schema <schema.json>] [--overwrite] [--keep-staging]
    python -m tools.xfmt sqlite-out <table.dbf> <db.sqlite> --table <t> [--replace]
                                    [--keep-staging]
    python -m tools.xfmt geojson-in  <source.geojson|.geojsons> --table <NAME> --dest <folder>
                                     [--format GEOJSON|GEOJSONSEQ] [--schema <schema.json>]
                                     [--overwrite] [--keep-staging]
    python -m tools.xfmt geojson-out <table.dbf> <out.geojson|.geojsons> [--geometry <field>]
                                     [--id <field>] [--format GEOJSON|GEOJSONSEQ]
                                     [--original-names] [--keep-staging]
    python -m tools.xfmt vcard-in  <source.vcf> --table <NAME> --dest <folder>
                                   [--overwrite] [--keep-staging]
    python -m tools.xfmt vcard-out <NAME>PROP.dbf <out.vcf> [--version 4.0|3.0]
                                   [--keep-staging]
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from .csvfmt import ConvertError, csv_in, csv_out
from .engine import EngineError
from .jsonfmt import json_in, json_out
from .geojsonfmt import geojson_in, geojson_out
from .sqlitefmt import sqlite_in, sqlite_out
from .vcardfmt import vcard_in, vcard_out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="python -m tools.xfmt")
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("csv-in", help="load a CSV file into a new x64 table")
    a.add_argument("source", type=Path)
    a.add_argument("--table", required=True)
    a.add_argument("--dest", required=True, type=Path)
    a.add_argument("--schema", type=Path, help="schema_json_v1 file instead of IMPORTSQL SCHEMA")
    a.add_argument("--overwrite", action="store_true")
    a.add_argument("--keep-staging", action="store_true")
    b = sub.add_parser("csv-out", help="write an x64 table to CSV with memo text")
    b.add_argument("table", type=Path)
    b.add_argument("out", type=Path)
    b.add_argument("--original-names", action="store_true",
                   help="header from <T>.ddl.json source_name (the source's own column names)")
    b.add_argument("--keep-staging", action="store_true")
    c = sub.add_parser("json-in", help="load a JSON or NDJSON file into a new x64 table")
    c.add_argument("source", type=Path)
    c.add_argument("--table", required=True)
    c.add_argument("--dest", required=True, type=Path)
    c.add_argument("--format", choices=["JSON", "NDJSON", "json", "ndjson"],
                   help="default: NDJSON for .ndjson/.jsonl, else JSON")
    c.add_argument("--schema", type=Path, help="schema_json_v1 file instead of IMPORTSQL SCHEMA")
    c.add_argument("--overwrite", action="store_true")
    c.add_argument("--keep-staging", action="store_true")
    d = sub.add_parser("json-out", help="write an x64 table to JSON or NDJSON with memo text")
    d.add_argument("table", type=Path)
    d.add_argument("out", type=Path)
    d.add_argument("--format", choices=["JSON", "NDJSON", "json", "ndjson"],
                   help="default: NDJSON for .ndjson/.jsonl, else JSON")
    d.add_argument("--original-names", action="store_true",
                   help="keys from <T>.ddl.json source_name (the source's own keys)")
    d.add_argument("--keep-staging", action="store_true")
    e = sub.add_parser("sqlite-in", help="load one SQLite table into a new x64 table")
    e.add_argument("source", type=Path)
    e.add_argument("--source-table", required=True, help="the SQLite table or view to read")
    e.add_argument("--table", required=True, help="the new x64 table's name")
    e.add_argument("--dest", required=True, type=Path)
    e.add_argument("--schema", type=Path, help="schema_json_v1 file instead of DDL SCHEMA FROM SQLITE")
    e.add_argument("--overwrite", action="store_true")
    e.add_argument("--keep-staging", action="store_true")
    g = sub.add_parser("sqlite-out", help="write an x64 table as one table of a SQLite database")
    g.add_argument("table", type=Path)
    g.add_argument("out", type=Path)
    g.add_argument("--table", dest="sqlite_table", required=True, help="the SQLite table to write")
    g.add_argument("--replace", action="store_true", help="replace that table if it exists")
    g.add_argument("--keep-staging", action="store_true")
    h = sub.add_parser("geojson-in", help="load GeoJSON or GeoJSONSeq features into a new x64 table")
    h.add_argument("source", type=Path)
    h.add_argument("--table", required=True)
    h.add_argument("--dest", required=True, type=Path)
    h.add_argument("--format", choices=["GEOJSON", "GEOJSONSEQ", "geojson", "geojsonseq"],
                   help="default: GEOJSONSEQ for .geojsons/.geojsonl/.geojsonseq, else GEOJSON")
    h.add_argument("--schema", type=Path, help="schema_json_v1 file instead of IMPORTSQL SCHEMA")
    h.add_argument("--overwrite", action="store_true")
    h.add_argument("--keep-staging", action="store_true")
    k = sub.add_parser("geojson-out", help="write an x64 table as GeoJSON or GeoJSONSeq features")
    k.add_argument("table", type=Path)
    k.add_argument("out", type=Path)
    k.add_argument("--geometry", default="GEOMETRY", help="the field holding GeoJSON geometry text")
    k.add_argument("--id", dest="id_field", help="the field to write as the feature id")
    k.add_argument("--format", choices=["GEOJSON", "GEOJSONSEQ", "geojson", "geojsonseq"],
                   help="default: GEOJSONSEQ for .geojsons/.geojsonl/.geojsonseq, else GEOJSON")
    k.add_argument("--original-names", action="store_true",
                   help="property keys from <T>.ddl.json source_name (the source's own keys)")
    k.add_argument("--keep-staging", action="store_true")
    v = sub.add_parser("vcard-in", help="load a vCard file into <NAME> (cards) and <NAME>PROP "
                                        "(properties), both or neither")
    v.add_argument("source", type=Path)
    v.add_argument("--table", required=True)
    v.add_argument("--dest", required=True, type=Path)
    v.add_argument("--overwrite", action="store_true")
    v.add_argument("--keep-staging", action="store_true")
    w = sub.add_parser("vcard-out", help="write a vCard property table (<NAME>PROP) as a .vcf file")
    w.add_argument("table", type=Path)
    w.add_argument("out", type=Path)
    w.add_argument("--version", default="4.0", choices=["4.0", "3.0"])
    w.add_argument("--keep-staging", action="store_true")
    args = ap.parse_args(argv)
    try:
        if args.cmd == "csv-in":
            r = csv_in(args.source, args.table, args.dest, args.schema,
                       args.overwrite, args.keep_staging)
            print(f"xfmt csv-in: OK -- {r.rows} row(s) into {r.dest_dbf}, "
                  f"{len(r.fields)} field(s), verified against the source")
            for n in r.notes:
                print(f"xfmt csv-in: NOTE -- {n}")
        elif args.cmd == "csv-out":
            n = csv_out(args.table, args.out, args.original_names, args.keep_staging)
            print(f"xfmt csv-out: OK -- {n} row(s) to {args.out.resolve()}")
        elif args.cmd == "json-in":
            r = json_in(args.source, args.table, args.dest, args.schema, args.format,
                        args.overwrite, args.keep_staging)
            print(f"xfmt json-in: OK -- {r.rows} record(s) into {r.dest_dbf}, "
                  f"{len(r.fields)} field(s), verified against the source")
        elif args.cmd == "json-out":
            n = json_out(args.table, args.out, args.format, args.original_names, args.keep_staging)
            print(f"xfmt json-out: OK -- {n} record(s) to {args.out.resolve()}")
        elif args.cmd == "sqlite-in":
            r = sqlite_in(args.source, args.source_table, args.table, args.dest, args.schema,
                          args.overwrite, args.keep_staging)
            print(f"xfmt sqlite-in: OK -- {r.rows} row(s) into {r.dest_dbf}, "
                  f"{len(r.fields)} field(s), verified against the source")
        elif args.cmd == "geojson-in":
            r = geojson_in(args.source, args.table, args.dest, args.schema, args.format,
                           args.overwrite, args.keep_staging)
            print(f"xfmt geojson-in: OK -- {r.rows} feature(s) into {r.dest_dbf}, "
                  f"{len(r.fields)} field(s), verified against the source")
        elif args.cmd == "geojson-out":
            n = geojson_out(args.table, args.out, args.geometry, args.id_field, args.format,
                            args.original_names, args.keep_staging)
            print(f"xfmt geojson-out: OK -- {n} feature(s) to {args.out.resolve()}, verified")
        elif args.cmd == "vcard-in":
            r = vcard_in(args.source, args.table, args.dest, args.overwrite, args.keep_staging)
            print(f"xfmt vcard-in: OK -- {r.rows} card(s) into {r.dest_dbf}, "
                  f"{r.notes[0]}, verified against the source")
        elif args.cmd == "vcard-out":
            n = vcard_out(args.table, args.out, args.version, args.keep_staging)
            print(f"xfmt vcard-out: OK -- {n} card(s) to {args.out.resolve()} "
                  f"(vCard {args.version}), verified")
        else:
            n = sqlite_out(args.table, args.out, args.sqlite_table, args.replace, args.keep_staging)
            print(f"xfmt sqlite-out: OK -- {n} row(s) to {args.out.resolve()} "
                  f"table {args.sqlite_table}, verified")
        return 0
    except (ConvertError, EngineError) as exc:
        print(f"xfmt {args.cmd}: REFUSED -- {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
