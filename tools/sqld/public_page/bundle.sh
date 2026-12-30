#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: sqld
# layer: launcher
# owns: one file with all the public SQL page needs: programs, page and sample tables
# project: project.x64base.gui
# lane: AIF-215
# owner: member.derald
# status: experimental
# entry: tools/sqld/public_page/bundle.sh <folder with the built programs> <new .tar.gz>
# invoked_by: manual
#
# Run it on Ubuntu 24.04 (WSL is fine), the system of the small server, which has too
# little memory to build. README.md beside this file says what to do with the result.
# In the file: x64base_sqld, sqld_new_login, Node.js, the built page and Cascade's
# made-up tables. No login, no token, and nothing else of dottalkpp/data.
set -euo pipefail
[[ $# -eq 2 ]] || { echo "usage: bundle.sh <folder with the built programs> <new .tar.gz>" >&2; exit 2; }
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
programs="$(cd "$1" && pwd)"
out="$(realpath -m "$2")"
[[ ! -e "$out" ]] || { echo "There is a file already at $out" >&2; exit 1; }
for p in x64base_sqld sqld_new_login; do
  [[ -x "$programs/$p" ]] || { echo "No $p in $programs. Build it: cmake --build <build folder> --target x64base_sqld sqld_new_login" >&2; exit 1; }
done
node="$(readlink -f "$(command -v node)")"
"$node" -e 'const [a, b] = process.versions.node.split(".").map(Number); process.exit(a > 20 || (a === 20 && b >= 9) ? 0 : 1)' || { echo "The page needs Node.js 20.9 or later" >&2; exit 1; }
! ldd "$node" | grep -q libnode || { echo "This Node.js is in pieces (Ubuntu's own package). Use the one from https://nodejs.org" >&2; exit 1; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
to="$work/x64base-public-page"
mkdir -p "$to"/{bin,tables}
install -m 755 "$programs/x64base_sqld" "$programs/sqld_new_login" "$node" "$to/bin/"
strip "$to/bin/x64base_sqld" "$to/bin/sqld_new_login"

web="$repo/gui/web"
( cd "$web"
  [[ node_modules/.package-lock.json -nt package-lock.json ]] || npm ci --no-audit --no-fund
  UIDEF_WEB_STANDALONE=1 NEXT_TELEMETRY_DISABLED=1 "$node" node_modules/next/dist/bin/next build )
cp -r "$web/.next/standalone" "$to/page"
cp -r "$web/.next/static" "$to/page/gui/web/.next/static"

# Only tables git holds: a working copy beside them can have anybody's edits in it.
cascade=dottalkpp/data/systems/cascade_erp
git -C "$repo" ls-files -z -- "$cascade/dbf" "$cascade/app/menu" "$cascade/app/screens" dottalkpp/data/apps/HOUSE_Themes.dbf | while IFS= read -r -d '' f; do
  case "$f" in *.dbf|*.dtx) git -C "$repo" show "HEAD:$f" > "$to/tables/$(basename "$f")" ;; esac
done
cp "$here"/{setup.sh,Caddyfile,README.md,x64base-sqld.service,x64base-page.service,sqld.json,logrotate} "$to/"
git -C "$repo" rev-parse HEAD > "$to/COMMIT"
tar -C "$work" --owner=0 --group=0 -czf "$out" x64base-public-page
echo "$out  $(du -h "$out" | cut -f1), $(ls "$to/tables" | wc -l) table files, commit $(cut -c1-9 "$to/COMMIT")"
