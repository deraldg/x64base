#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: Linux launch of any house app from its row in HOUSE_Apps (same layout as Start-HouseApp.ps1)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: dottalkpp/data/apps/start_house_app.sh [<App_ID> [--reset | --check]]
#
# With no App_ID it lists the apps. Needs a root build with the Workbench on and
# LMDB indexes:
#   cmake -S . -B build-wb -DDOTTALK_BUILD_UIDEF_WORKBENCH=ON -DDOTTALK_INDEX_MODE=LMDB
#   cmake --build build-wb --target dottalkpp house_app cascade_app sap_app foxpro_app
# --reset moves the old copy aside (data.old-<stamp>); nothing is deleted.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"                 # dottalkpp/data
REPO="$(cd "$ROOT/../.." && pwd)"
BUILD="${HOUSE_APP_BUILD:-${CASCADE_APP_BUILD:-$REPO/build-wb}}"
APPS="$HERE/HOUSE_Apps.dbf"
CLI="$BUILD/src/dottalkpp"
CHECK="$BUILD/uidef/house_app_check"
[[ -x "$CHECK" ]] || { echo "house_app_check is not built at $CHECK (set HOUSE_APP_BUILD)"; exit 1; }
[[ $# -gt 0 ]] || { "$CHECK" "$APPS"; exit 0; }

ID="$1"; WHAT="${2:-}"
said="$("$CHECK" "$APPS" "$ID" --row)" || { echo "$said"; exit 2; }
declare -A row
while IFS= read -r line; do row["${line%%=*}"]="${line#*=}"; done <<< "$said"
APP="$ROOT/${row[Folder]}"
TABLES="$ROOT/${row[Tables]}"
DATA="$APP/data"
DBF="$DATA/dbf"
SHIPPED="$APP/menu/${row[Menu]}.dbf"
MENU="$DBF/${row[Menu]}.dbf"
EXE="$BUILD/uidef/${row[Program]}"

check() {
  if [[ -f "$MENU" ]]; then "$CHECK" "$APPS" "$ID" --data "$ROOT" --copy "$DBF"
  else "$CHECK" "$APPS" "$ID" --data "$ROOT"; fi
}
# Only check the row and the menu, by the rules the app uses, and start nothing.
if [[ "$WHAT" == "--check" ]]; then check; exit; fi

# An app with its own table definitions (tables/*.dts in its folder) builds its
# tables from them; the others copy theirs. tables.stamp in the copy says which
# definitions made it: a copy made from others, or from none, is moved aside once.
BUILD_TABLES="$(ls "$APP"/tables/*.dts 2>/dev/null | head -1 || true)"
STAMP=""; [[ -z "$BUILD_TABLES" ]] || STAMP="$(cat "$APP"/tables/* | sha256sum | cut -d' ' -f1)"
if [[ -d "$DATA" ]] && [[ "$WHAT" == "--reset" || ( -n "$STAMP" && "$(cat "$DATA/tables.stamp" 2>/dev/null)" != "$STAMP" ) ]]; then
  [[ "$WHAT" == "--reset" ]] || echo "This app's tables have new definitions, so it gets a new copy."
  mv "$DATA" "$APP/data.old-$(date +%Y%m%d-%H%M%S)"
  echo "Old copy moved aside (not deleted)."
fi
[[ -x "$EXE" ]] || { echo "${row[Program]} is not built at $EXE (set HOUSE_APP_BUILD)"; exit 1; }

# True when the app takes this file's table: every table, or the ones listed.
listed() { local t="${1##*/}"; [[ -z "${row[Table_List]}" || " ${row[Table_List]} " == *" ${t%.*} "* ]]; }

if [[ ! -d "$DBF" ]]; then
  echo "Making the app's data copy in $DATA"
  mkdir -p "$DBF" "$DATA/logs"
  if [[ -n "$BUILD_TABLES" ]]; then
    mkdir -p "$DATA/schemas"
    printf '%s\n' "SET PATH DBF $DBF" "SET PATH INDEXES $DBF" "SET PATH LMDB $DATA" "SET PATH TMP $DBF" "DOTSCRIPT $BUILD_TABLES" > "$DATA/tables.dts"
    (cd "$ROOT" && "$CLI" --script "$DATA/tables.dts" > "$DATA/tables.log" 2>&1) || true
    # Every table the row lists, or every one that has a definition.
    made="${row[Table_List]:-$(cd "$APP/tables" && ls ./*.schema.json | sed 's#^\./##; s#\.schema\.json$##')}"
    for t in $made; do [[ -f "$DBF/$t.dbf" ]] || echo "WARNING: $t was not built; see $DATA/tables.log"; done
    echo "$STAMP" > "$DATA/tables.stamp"
  else
    for f in "$TABLES"/*; do [[ -f "$f" ]] && listed "$f" && cp "$f" "$DBF"/; done || true
  fi
  SCHEMAS="$(dirname "$TABLES")/schemas"; CAPTIONS="${row[Captions]:+$ROOT/${row[Captions]}}"
  if [[ -f "$SCHEMAS/SYSDISPFLD.dbf" ]]; then cp -r "$SCHEMAS" "$DATA/schemas"
  elif [[ -d "$CAPTIONS" ]]; then
    mkdir -p "$DATA/schemas"
    first="$(ls "$DBF"/*.dbf | head -1)"
    { for j in "$CAPTIONS"/*.domains.json; do [[ -f "$j" ]] && echo "DDL DISPLAY FROM $j TO $first"; done
      for j in "$CAPTIONS"/*.display.json; do t="${j##*/}"; t="$DBF/${t%.display.json}.dbf"
        [[ -f "$t" ]] && echo "DDL DISPLAY FROM $j TO $t"; done; true; } > "$DATA/captions.dts"
    (cd "$DATA" && "$CLI" --script "$DATA/captions.dts" > "$DATA/captions.log" 2>&1) || true
    [[ -f "$DATA/schemas/SYSDISPFLD.dbf" ]] || echo "WARNING: the captions were not stored; see $DATA/captions.log"
  else echo "WARNING: this database has no captions, so the lists will show field names"; fi
fi

if [[ -n "${row[Keys]}" && ! -f "$DATA/keys.log" ]]; then
  { echo "SET PATH DBF $DBF"
    for k in ${row[Keys]}; do echo "USE ${k%%.*} NOINDEX"; echo "SET UNIQUE FIELD ${k#*.} PRIMARY"; echo "CLOSE ALL"; done; } > "$DATA/keys.dts"
  (cd "$DATA" && "$CLI" --script "$DATA/keys.dts" > "$DATA/keys.log" 2>&1) || true
fi

# The app's menu is a table; a copy without it gets the shipped one.
[[ -f "$MENU" ]] || cp "$SHIPPED" "$MENU"
said="$(check)" || echo "$said"

# Every run: copy in a missing CDX, then build an LMDB env from the copy's
# current rows for each table that has none (same rule as Start-HouseApp.ps1).
if [[ -n "${row[Indexes]}" ]]; then
  for c in "$ROOT/${row[Indexes]}"/*.cdx; do b="$(basename "$c")"
    if [[ -f "$DBF/${b%.cdx}.dbf" && ! -f "$DBF/$b" ]]; then cp "$c" "$DBF/$b"; fi; done
  todo=(); for c in "$DBF"/*.cdx; do b="$(basename "$c")"; [[ -d "$DATA/$b.d" ]] || todo+=("${b%.cdx}"); done
  if (( ${#todo[@]} )); then
    script="$DATA/index_build.dts"
    { echo "SET PATH DBF $DBF"; echo "SET PATH INDEXES $DBF"; echo "SET PATH LMDB $DATA"
      for t in "${todo[@]}"; do echo "USE $t"; echo "BUILDLMDB YES QUIET"; echo "CLOSE ALL"; done; } > "$script"
    (cd "$DATA" && "$CLI" --script "$script" > "$DATA/index_build.log" 2>&1) || true
    echo "LMDB envs in the copy: $(ls -d "$DATA"/*.cdx.d 2>/dev/null | wc -l) of $(ls "$DBF"/*.cdx | wc -l)"
  fi
fi

mkdir -p "$DATA/logs"
cd "$DATA"
UIDEF_DATA_ROOT="$ROOT" UIDEF_DBF_ROOT="$DBF" UIDEF_LMDB_ROOT="$DATA" UIDEF_MENU="$MENU" \
  UIDEF_APPS="$APPS" UIDEF_APP="${row[App_ID]}" exec "$EXE" > "$DATA/logs/${row[Program]}-$(date +%Y%m%d-%H%M%S).log" 2>&1
