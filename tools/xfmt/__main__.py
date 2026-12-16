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
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from .csvfmt import ConvertError, csv_in, csv_out
from .engine import EngineError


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
    args = ap.parse_args(argv)
    try:
        if args.cmd == "csv-in":
            r = csv_in(args.source, args.table, args.dest, args.schema,
                       args.overwrite, args.keep_staging)
            print(f"xfmt csv-in: OK -- {r.rows} row(s) into {r.dest_dbf}, "
                  f"{len(r.fields)} field(s), verified against the source")
            for n in r.notes:
                print(f"xfmt csv-in: NOTE -- {n}")
        else:
            n = csv_out(args.table, args.out, args.original_names, args.keep_staging)
            print(f"xfmt csv-out: OK -- {n} row(s) to {args.out.resolve()}")
        return 0
    except (ConvertError, EngineError) as exc:
        print(f"xfmt {args.cmd}: REFUSED -- {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
