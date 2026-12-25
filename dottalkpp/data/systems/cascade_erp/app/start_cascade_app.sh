#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: Linux launch of cascade_app over its own data copy (same layout as Start-CascadeApp.ps1)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: dottalkpp/data/systems/cascade_erp/app/start_cascade_app.sh [--reset | --check-menu]
#
# Needs a root build with the Workbench on and LMDB indexes:
#   cmake -S . -B build-wb -DDOTTALK_BUILD_UIDEF_WORKBENCH=ON -DDOTTALK_INDEX_MODE=LMDB
#   cmake --build build-wb --target dottalkpp cascade_app
# --reset moves the old copy aside (data.old-<stamp>); nothing is deleted.
set -euo pipefail
APP="$(cd "$(dirname "$0")" && pwd)"
SYS="$(dirname "$APP")"
REPO="$(cd "$APP/../../../../.." && pwd)"
DATA="$APP/data"
DBF="$DATA/dbf"
BUILD="${CASCADE_APP_BUILD:-$REPO/build-wb}"
EXE="$BUILD/uidef/cascade_app"
CLI="$BUILD/src/dottalkpp"
CHECK="$BUILD/uidef/cascade_menu_check"

# Only check the menu table, by the rules the app uses, and start nothing.
if [[ "${1:-}" == "--check-menu" ]]; then
  M="$DBF/CASCADE_App_Menu.dbf"; T="$DBF"
  [[ -f "$M" ]] || { M="$APP/menu/CASCADE_App_Menu.dbf"; T="$SYS/dbf"; }
  exec "$CHECK" "$M" --tables "$T"
fi

if [[ "${1:-}" == "--reset" && -d "$DATA" ]]; then
  mv "$DATA" "$APP/data.old-$(date +%Y%m%d-%H%M%S)"
  echo "Old copy moved aside (not deleted)."
fi
[[ -x "$EXE" ]] || { echo "cascade_app not built at $EXE (set CASCADE_APP_BUILD)"; exit 1; }

if [[ ! -d "$DBF" ]]; then
  echo "Making the app's data copy in $DATA"
  mkdir -p "$DBF" "$DATA/logs"
  cp "$SYS"/dbf/* "$DBF"/
  cp "$SYS"/indexes/*.cdx "$DBF"/
  if [[ -f "$SYS/schemas/SYSDISPFLD.dbf" ]]; then cp -r "$SYS/schemas" "$DATA/schemas"
  else echo "WARNING: no display catalog in $SYS/schemas (not committed); run scripts/cascade_erp_display.dts, then --reset"; fi
fi

# The app's menu is a table; a copy without it gets the shipped one.
MENU="$DBF/CASCADE_App_Menu.dbf"
[[ -f "$MENU" ]] || cp "$APP/menu/CASCADE_App_Menu.dbf" "$MENU"
if [[ -x "$CHECK" ]]; then said="$("$CHECK" "$MENU" --tables "$DBF")" || echo "$said"; fi

# Every run: copy in a missing CDX, then build an LMDB env from the copy's
# current rows for each table that has none (same rule as Start-CascadeApp.ps1).
for c in "$SYS"/indexes/*.cdx; do b="$(basename "$c")"
  [[ -f "$DBF/${b%.cdx}.dbf" && ! -f "$DBF/$b" ]] && cp "$c" "$DBF/$b"; done
todo=(); for c in "$DBF"/*.cdx; do b="$(basename "$c")"; [[ -d "$DATA/$b.d" ]] || todo+=("${b%.cdx}"); done
if (( ${#todo[@]} )); then
  script="$DATA/index_build.dts"
  { echo "SET PATH DBF $DBF"; echo "SET PATH INDEXES $DBF"; echo "SET PATH LMDB $DATA"
    for t in "${todo[@]}"; do echo "USE $t"; echo "BUILDLMDB YES QUIET"; echo "CLOSE ALL"; done; } > "$script"
  (cd "$DATA" && "$CLI" --script "$script" > "$DATA/index_build.log" 2>&1) || true
  echo "LMDB envs in the copy: $(ls -d "$DATA"/*.cdx.d 2>/dev/null | wc -l) of $(ls "$DBF"/*.cdx | wc -l)"
fi

mkdir -p "$DATA/logs"
cd "$DATA"
UIDEF_DATA_ROOT="$REPO/dottalkpp/data" UIDEF_DBF_ROOT="$DBF" UIDEF_LMDB_ROOT="$DATA" UIDEF_MENU="$MENU" exec "$EXE" > "$DATA/logs/cascade_app-$(date +%Y%m%d-%H%M%S).log" 2>&1
