#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: packaging
# layer: generator
# owns: the licenses/ folder and THIRD_PARTY_NOTICES.txt of an installed package, and the check that both are complete
# project: project.x64base.runtime
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: python tools/packaging/package_licenses.py collect|check --root . --vcpkg <installed> --triplet <t> --package <dir>
# invoked_by: cmake:install (CMakeLists.txt), .github/workflows/release.yml, ctest package_licenses_test
"""Put the license of every outside piece into the package, byte for byte.

vcpkg records each installed port in <installed>/vcpkg/info/*.list and puts its
license at <installed>/<triplet>/share/<port>/copyright. Each port must have a
row in config/package/outside_pieces.csv saying whether it is packaged. A port
with no row, a missing text, or a text that only points elsewhere stops the
install, so a new piece cannot ship without its notice.
"""

from __future__ import annotations

import argparse
import csv
import shutil
import sys
from pathlib import Path

INDEX = "THIRD_PARTY_NOTICES.txt"
# A shorter text is a pointer, not a license ("Please see the file LICENCE").
MIN_TEXT = 400
SHORT_TEXT_OK = {"sqlite3"}  # public domain, said in one line


class LicenseError(Exception):
    pass


def read_pieces(root: Path) -> dict[str, dict[str, str]]:
    path = root / "config" / "package" / "outside_pieces.csv"
    with path.open(encoding="utf-8", newline="") as handle:
        pieces = {row["PIECE"]: row for row in csv.DictReader(handle)}
    for name, row in pieces.items():
        if row["PACKAGED"] not in {"yes", "no", "header"}:
            raise LicenseError(f"{path.name}: {name} has PACKAGED={row['PACKAGED']!r}")
    return pieces


def installed_ports(vcpkg: Path, triplet: str) -> dict[str, tuple[str, list[str]]]:
    """Port -> (version, files), from vcpkg's own record of this build."""
    ports: dict[str, tuple[str, list[str]]] = {}
    suffix = f"_{triplet}.list"
    for path in sorted((vcpkg / "vcpkg" / "info").glob(f"*{suffix}")):
        port, version = path.name[: -len(suffix)].split("_", 1)
        if not port.startswith("vcpkg-"):  # vcpkg's own build helpers
            ports[port] = (version, path.read_text(encoding="utf-8").split("\n"))
    if not ports:
        raise LicenseError(f"no installed vcpkg ports for {triplet} under {vcpkg}")
    return ports


def license_sources(args: argparse.Namespace) -> dict[str, tuple[str, Path]]:
    """Piece -> (version, license file) for everything this build packages."""
    pieces = read_pieces(args.root)
    sources: dict[str, tuple[str, Path]] = {}
    for port, (version, _) in installed_ports(args.vcpkg, args.triplet).items():
        if port not in pieces:
            raise LicenseError(
                f"{port} {version} has no row in config/package/outside_pieces.csv; "
                "add one, and credit it in CREDITS.md")
        if pieces[port]["PACKAGED"] == "no":
            continue
        kept = args.root / "config" / "package" / "licenses" / f"{port}.txt"
        source = kept if kept.is_file() else (
            args.vcpkg / args.triplet / "share" / port / "copyright")
        if not source.is_file():
            raise LicenseError(f"{port} {version}: no license text at {source}")
        if source.stat().st_size < MIN_TEXT and port not in SHORT_TEXT_OK:
            raise LicenseError(
                f"{port} {version}: {source} is too short to be a license; "
                f"put the real text in config/package/licenses/{port}.txt")
        sources[port] = (version, source)
    if args.duckdb_header:
        sources["duckdb"] = ("", args.root / "third_party" / "duckdb" / "LICENSE")
    return dict(sorted(sources.items()))


def index_text(pieces: dict[str, dict[str, str]], sources: dict[str, tuple[str, Path]]) -> str:
    lines = [
        "Outside software in this package",
        "================================",
        "",
        "x64base / DotTalk++ itself is under the license in LICENSE.",
        "It contains or uses the software below. Each piece belongs to its authors",
        "and is under its own license, whose unchanged text is in the file named.",
        "Sample data and fonts carry their licenses beside them, under data/.",
        "",
    ]
    for port, (version, _) in sources.items():
        row = pieces[port]
        lines.append(f"{row['NAME']} {version}".rstrip() + f": licenses/{port}.txt")
        if row["NOTE"]:
            lines.append(f"    {row['NOTE']}")
    return "\n".join(lines) + "\n"


def collect(args: argparse.Namespace) -> int:
    sources = license_sources(args)
    target = args.package / "licenses"
    target.mkdir(parents=True, exist_ok=True)
    for port, (_, source) in sources.items():
        shutil.copyfile(source, target / f"{port}.txt")
    (args.package / INDEX).write_bytes(
        index_text(read_pieces(args.root), sources).encode("utf-8"))
    print(f"package licenses: {len(sources)} outside pieces")
    return 0


def check(args: argparse.Namespace) -> int:
    """The finished package: our license, every notice, and no unknown DLL."""
    sources = license_sources(args)
    problems: list[str] = []
    ours = args.package / "LICENSE"
    if not ours.is_file() or b"GNU GENERAL PUBLIC LICENSE" not in ours.read_bytes():
        problems.append("LICENSE is missing or is not the GPL text")
    index = args.package / INDEX
    if (not index.is_file()
            or index.read_bytes() != index_text(read_pieces(args.root), sources).encode("utf-8")):
        problems.append(f"{INDEX} is missing or out of date")
    for port, (_, source) in sources.items():
        copy = args.package / "licenses" / f"{port}.txt"
        if not copy.is_file() or copy.read_bytes() != source.read_bytes():
            problems.append(f"licenses/{port}.txt is missing or changed")
    owners = {
        Path(line).name.lower(): port
        for port, (_, files) in installed_ports(args.vcpkg, args.triplet).items()
        for line in files if line.lower().rstrip().endswith(".dll")
    }
    for dll in sorted((args.package / "bin").glob("*.dll")):
        port = owners.get(dll.name.lower())
        if port not in sources:
            problems.append(f"bin/{dll.name} comes from "
                            f"{port or 'an unknown source'}, which has no notice in the package")
    for problem in problems:
        print(f"FAIL {problem}", file=sys.stderr)
    if not problems:
        print(f"package licenses: PASS, {len(sources)} outside pieces")
    return 1 if problems else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("mode", choices=["collect", "check"])
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--vcpkg", type=Path, required=True)
    parser.add_argument("--triplet", required=True)
    parser.add_argument("--package", type=Path, required=True)
    parser.add_argument("--duckdb-header", action="store_true",
                        help="the build includes third_party/duckdb/duckdb.h")
    args = parser.parse_args(argv)
    try:
        return collect(args) if args.mode == "collect" else check(args)
    except LicenseError as error:
        print(f"FAIL {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
