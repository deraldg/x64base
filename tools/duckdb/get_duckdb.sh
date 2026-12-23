#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: duckdb
# layer: tool
# owns: the optional download of the DuckDB library for the DUCKDB command (Linux, macOS)
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: bash tools/duckdb/get_duckdb.sh [OUT_DIR]
#
# Twin of Get-DuckDB.ps1; both read duckdb_release.csv. OUT_DIR is the folder
# that holds the dottalkpp program. DUCKDB_ARCHIVE=<file> uses a copy already
# downloaded (still checked).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
out="${1:-$root/dottalkpp/bin}"

case "$(uname -s)-$(uname -m)" in
  Linux-x86_64)          platform=linux-amd64 ;;
  Linux-aarch64)         platform=linux-arm64 ;;
  Darwin-*)              platform=osx-universal ;;
  *) echo "No pinned DuckDB build for $(uname -s) $(uname -m)" >&2; exit 2 ;;
esac
row="$(tr -d '\r' < "$here/duckdb_release.csv" | awk -F, -v p="$platform" '$2 == p')"
IFS=, read -r version _ asset want library <<< "$row"
[ -n "$library" ] || { echo "duckdb_release.csv has no row for $platform" >&2; exit 2; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
file="${DUCKDB_ARCHIVE:-}"
if [ -z "$file" ]; then
  file="$work/$asset"
  url="https://github.com/duckdb/duckdb/releases/download/v$version/$asset"
  echo "Downloading DuckDB $version ($platform)"
  echo "  $url"
  curl -fL --retry 3 -sS -o "$file" "$url"
fi

if command -v sha256sum >/dev/null; then have="$(sha256sum "$file")"; else have="$(shasum -a 256 "$file")"; fi
have="${have%% *}"
if [ "$have" != "$want" ]; then
  printf 'Fingerprint mismatch, nothing installed.\n  expected %s\n  got      %s\n' "$want" "$have" >&2
  exit 1
fi
echo "Fingerprint OK: $have"

mkdir "$work/unpack"
tar -xzf "$file" -C "$work/unpack" "$library"
mkdir -p "$out"
# A new file renamed into place: overwriting a library a running program has
# mapped would crash that program.
cp "$work/unpack/$library" "$out/.$library.new"
mv -f "$out/.$library.new" "$out/$library"
cp "$root/third_party/duckdb/LICENSE" "$out/DUCKDB_LICENSE.txt"
echo "Installed DuckDB $version: $out/$library"
echo "Check it in dottalkpp with:  DUCKDB VERSION"
echo "If that is an unknown command, dottalkpp is older than the command: build it, then try again."
