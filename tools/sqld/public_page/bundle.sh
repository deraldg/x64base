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
# In the file: x64base_sqld, sqld_new_login, Node.js, the built page, and the tables and
# moving screens of the apps named in APPS below, and the home page (home/). No login, no token, and nothing else of dottalkpp/data.
set -euo pipefail
# Rows of HOUSE_Apps; the first is the page's front door. sqld.json here names the same ones.
# Only data that may be public: made up, or free to pass on with its credit.
APPS=(cascade chinook students sap creamery boats)
PRACTICE=(cascade)         # and those a visitor may change, on a copy that is only theirs
SHOWS=(creamery boats)   # those of them whose company has moving screens (screens/index.html)
[[ $# -eq 2 ]] || { echo "usage: bundle.sh <folder with the built programs> <new .tar.gz>" >&2; exit 2; }
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
programs="$(cd "$1" && pwd)"
out="$(realpath -m "$2")"
[[ ! -e "$out" ]] || { echo "There is a file already at $out" >&2; exit 1; }
[[ -z "$(git -C "$repo" --no-optional-locks status --porcelain -uall -- gui/web bindings/js tools/sqld/public_page)" ]] || { echo "Commit first: the bundle names one commit, and these files differ from it. See git status -uall." >&2; exit 1; }
for p in x64base_sqld sqld_new_login; do
  [[ -x "$programs/$p" ]] || { echo "No $p in $programs. Build it: cmake --build <build folder> --target x64base_sqld sqld_new_login dottalkpp house_app_check" >&2; exit 1; }
done
for p in src/dottalkpp uidef/house_app_check; do
  [[ -x "$programs/$p" ]] || { echo "No $p in $programs, which makes the apps' tables. Build dottalkpp and house_app_check with DOTTALK_BUILD_UIDEF_WORKBENCH=ON" >&2; exit 1; }
done
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
to="$work/x64base-public-page"
mkdir -p "$to"/{bin,tables,practice,show,home} "$work/node"

# Node.js as nodejs.org makes it, today's newest of this line, and not the one on this
# computer: that can be anybody's build, and the bundle may be given to others.
from=https://nodejs.org/dist/latest-v22.x
curl -fsS "$from/SHASUMS256.txt" -o "$work/node/sums"
file="$(awk '$2 ~ /^node-v[0-9.]+-linux-x64\.tar\.xz$/ { print $2 }' "$work/node/sums")"
[[ -n "$file" ]] || { echo "No Node.js for Linux in $from/SHASUMS256.txt" >&2; exit 1; }
curl -fsS "$from/$file" -o "$work/node/$file"
( cd "$work/node" && grep -F "  $file" sums | sha256sum -c --quiet - && tar xJf "$file" --strip-components=1 "${file%.tar.xz}/bin/node" "${file%.tar.xz}/LICENSE" )
node="$work/node/bin/node"
install -m 755 "$programs/x64base_sqld" "$programs/sqld_new_login" "$node" "$to/bin/"
install -m 644 "$here/warm.mjs" "$to/bin/"
strip "$to/bin/x64base_sqld" "$to/bin/sqld_new_login"

web="$repo/gui/web"
( cd "$web"
  [[ node_modules/.package-lock.json -nt package-lock.json ]] || npm ci --no-audit --no-fund
  UIDEF_WEB_STANDALONE=1 NEXT_TELEMETRY_DISABLED=1 "$node" node_modules/next/dist/bin/next build )
cp -r "$web/.next/standalone" "$to/page"
cp -r "$web/.next/static" "$to/page/gui/web/.next/static"
json=/usr/share/doc/nlohmann-json3-dev/copyright   # Ubuntu's package, compiled into x64base_sqld
[[ -f "$json" ]] || { echo "There is no $json: install nlohmann-json3-dev" >&2; exit 1; }
"$node" "$here/licenses.mjs" "$to/page" "$web" "$work/node/LICENSE" "JSON for Modern C++ (in x64base_sqld)=$json" > "$to/THIRD_PARTY_LICENSES.txt"
cp "$repo/COPYING" "$to/LICENSE"

# Each app's data copy, made the way the app itself makes it, in a clean folder with only
# what git holds: the copy beside the app can have anybody's edits in it.
clean="$work/clean"
mkdir "$clean"
git -C "$repo" archive HEAD dottalkpp/data/apps dottalkpp/data/systems labtalk/house_schema/feed | tar -x -C "$clean"
mkdir -p "$clean/dottalkpp/data/indexes/x64"   # the student row names it; the page needs no index
rows=()
for app in "${APPS[@]}"; do
  HOUSE_APP_BUILD="$programs" "$clean/dottalkpp/data/apps/start_house_app.sh" "$app" --copy
  row="$("$programs/uidef/house_app_check" "$clean/dottalkpp/data/apps/HOUSE_Apps.dbf" "$app" --row)"
  data="$clean/dottalkpp/data/$(sed -n 's/^Folder=//p' <<< "$row")/data"
  mkdir -p "$to/tables/$app"/{dbf,schemas}
  find "$data/dbf" -maxdepth 1 -type f \( -iname '*.dbf' -o -iname '*.dtx' \) -exec cp {} "$to/tables/$app/dbf/" \;
  cp "$data/schemas"/SYSDISP* "$to/tables/$app/schemas/"   # captions
  # The page links to a company's moving screens, and they link back. Its folder holds the app's.
  if [[ " ${SHOWS[*]} " == *" $app "* ]]; then
    "$node" "$here/shows.mjs" "$(dirname "$(dirname "$data")")" "$to/show/$app" "/$app"
    row+=$'\n'"Show=/show/$app/screens/"
  fi
  # What practice copies are made from: the tables again, with the rules a changed row must
  # pass (the bundle's own <folder>_rules.dts) and its links between tables (meta).
  if [[ " ${PRACTICE[*]} " == *" $app "* ]]; then
    company="$(sed -n 's/^Folder=systems\/\([^/]*\).*/\1/p' <<< "$row")"
    from="$clean/dottalkpp/data/systems/$company"
    sed "s|^SET PATH DBF .*|SET PATH DBF $from/dbf|" "$from/scripts/${company}_rules.dts" > "$work/rules.dts"
    ( cd "$work" && "$programs/src/dottalkpp" --script "$work/rules.dts" ) > "$work/rules.log" 2>&1 || true
    [[ -s "$from/schemas/SYSRULEBIND.dbf" ]] || { echo "The rules of $app were not made:" >&2; tail -5 "$work/rules.log" >&2; exit 1; }
    mkdir -p "$to/practice/$app"
    cp -r "$to/tables/$app/dbf" "$to/tables/$app/schemas" "$from/meta" "$to/practice/$app/"
    cp "$from/schemas"/SYSRULE* "$to/practice/$app/schemas/"
    grep -q "/$app/1/live/dbf\"" "$here/sqld.json" || { echo "sqld.json has no practice copies for $app" >&2; exit 1; }
    row+=$'\n'"Practice=/var/lib/x64base-practice/$app"
  fi
  rows+=("$row")
done
# The same rows for the page (gui/web/lib/apps.js).
"$node" -e 'console.log(JSON.stringify(process.argv.slice(1).map((r) => Object.fromEntries(r.trim().split("\n").map((l) => [l.slice(0, l.indexOf("=")), l.slice(l.indexOf("=") + 1)]))), null, 1))' "${rows[@]}" > "$to/apps.json"
themes="$clean/dottalkpp/data/apps/HOUSE_Themes.csv"
"$node" "$here/home.mjs" "$to/apps.json" "$themes" "$clean/dottalkpp/data/systems/oregon_rain_forest/catalog/fonts" "$to/home"
for app in "${APPS[@]}"; do grep -q "/tables/$app/dbf\"" "$here/sqld.json" || { echo "sqld.json has no database for $app" >&2; exit 1; }; done
cp "$repo/dottalkpp/data/systems/chinook/LICENSE.md" "$to/tables/chinook/"
cp "$here"/{setup.sh,Caddyfile,Caddyfile.home,README.md,x64base-sqld.service,x64base-page.service,x64base-warm.service,sqld.json,logrotate} "$to/"
git -C "$repo" rev-parse HEAD > "$to/COMMIT"
tar -C "$work" --owner=0 --group=0 -czf "$out" x64base-public-page
echo "$out  $(du -h "$out" | cut -f1), $(find "$to/tables" -name '*.dbf' | wc -l) tables for ${APPS[*]}, commit $(cut -c1-9 "$to/COMMIT")"
