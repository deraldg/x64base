# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: the xfmt command line (csv-in, csv-out)
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt csv-in | csv-out   (run from the clone root)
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
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from .csvfmt import ConvertError, csv_in, csv_out
from .engine import EngineError
from .jsonfmt import json_in, json_out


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
        else:
            n = json_out(args.table, args.out, args.format, args.original_names, args.keep_staging)
            print(f"xfmt json-out: OK -- {n} record(s) to {args.out.resolve()}")
        return 0
    except (ConvertError, EngineError) as exc:
        print(f"xfmt {args.cmd}: REFUSED -- {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
