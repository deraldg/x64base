#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: Linux launch of any house app from its row in HOUSE_Apps (same layout as Start-HouseApp.ps1)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: dottalkpp/data/apps/start_house_app.sh [<App_ID> [--reset | --check | --copy] [--server host:port/db [--member key]]]
#
# With no App_ID it lists the apps. Needs a root build with the Workbench on and
# LMDB indexes:
#   cmake -S . -B build-wb -DDOTTALK_BUILD_UIDEF_WORKBENCH=ON -DDOTTALK_INDEX_MODE=LMDB
#   cmake --build build-wb --target dottalkpp house_app cascade_app sap_app
# --copy makes the app's data copy, with its captions, when there is none, and starts
# nothing (tools/sqld/public_page/bundle.sh packs such copies). It needs no window
# system and no app program.
# --reset moves the old copy aside (data.old-<stamp>); its tables are never deleted, and
# only the newest old copy keeps its indexes (clear_old_copy_indexes.sh).
# --server: the app asks x64base_sqld and opens no table itself, with the same
# rules as Start-HouseApp.ps1 -Server (default member member.ai.cascadeapp; the
# token is read from the file USER TOKEN writes, never from a command line).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"                 # dottalkpp/data
REPO="$(cd "$ROOT/../.." && pwd)"
BUILD="${HOUSE_APP_BUILD:-${CASCADE_APP_BUILD:-$REPO/build-wb}}"
APPS="${HOUSE_APPS_TABLE:-$HERE/HOUSE_Apps.dbf}"   # a solution (systems/solutions) has a table of its own
CLI="$BUILD/src/dottalkpp"
CHECK="$BUILD/uidef/house_app_check"
[[ -x "$CHECK" ]] || { echo "house_app_check is not built at $CHECK (set HOUSE_APP_BUILD)"; exit 1; }
[[ $# -gt 0 ]] || { "$CHECK" "$APPS"; exit 0; }

ID="$1"; shift
WHAT=""; SERVER=""; MEMBER="member.ai.cascadeapp"
while [[ $# -gt 0 ]]; do case "$1" in
  --reset|--check|--copy) WHAT="$1"; shift ;;
  --server) SERVER="${2:-}"; shift; shift || true
    [[ "$SERVER" =~ ^[^:/]+:[0-9]+/.+$ ]] || { echo "--server must be host:port/database, e.g. 127.0.0.1:8766/cascade"; exit 1; } ;;
  --member) MEMBER="${2:?--member needs a member key}"; shift 2 ;;
  *) echo "unknown option $1"; exit 1 ;;
esac; done
said="$("$CHECK" "$APPS" "$ID" --row)" || { echo "$said"; exit 2; }
declare -A row
while IFS= read -r line; do row["${line%%=*}"]="${line#*=}"; done <<< "$said"
APP="$ROOT/${row[Folder]}"
TABLES="$ROOT/${row[Tables]}"
DATA="$APP/data"
DBF="$DATA/dbf"
SHIPPED="$APP/menu/${row[Menu]}.dbf"
MENU="$DBF/${row[Menu]}.dbf"
THEMES="$DBF/HOUSE_Themes.dbf"
PREFS="$DBF/HOUSE_Prefs.dbf"
REGIONS="$DBF/HOUSE_Regions.dbf"
WORDS_SHIPPED=""; WORDS=""; if [[ -n "${row[Words]:-}" ]]; then WORDS_SHIPPED="$APP/words/${row[Words]}.dbf"; WORDS="$DBF/${row[Words]}.dbf"; fi   # the app's own words in other languages
EXE="$BUILD/uidef/${row[Program]}"

check() {
  if [[ -f "$MENU" ]]; then "$CHECK" "$APPS" "$ID" --data "$ROOT" --copy "$DBF"
  else "$CHECK" "$APPS" "$ID" --data "$ROOT"; fi
}
# Only check the row and the menu, by the rules the app uses, and start nothing.
if [[ "$WHAT" == "--check" ]]; then check; exit; fi

start_client() {
  local state="${X64BASE_BBS_STATE:-$HOME/.local/share/x64base/bbs}" menu="$MENU" logs="$APP/client/logs"
  local token="$state/tokens/$MEMBER.token"
  [[ -x "$EXE" ]] || { echo "${row[Program]} is not built at $EXE (set HOUSE_APP_BUILD)"; exit 1; }
  [[ -f "$token" ]] || { echo "No token file for $MEMBER at $token. As the owner, in the CLI:"
    echo "USER ADD $MEMBER AI ; USER GRANT data.sql.read TO $MEMBER ; USER GRANT data.sql.write TO $MEMBER ; USER TOKEN $MEMBER ; USER SAVE"
    exit 1; }
  [[ -f "$menu" ]] || menu="$SHIPPED"
  [[ -f "$THEMES" ]] || THEMES="$HERE/HOUSE_Themes.dbf"
  [[ -f "$PREFS" ]] || PREFS="$HERE/HOUSE_Prefs.dbf"
  [[ -f "$REGIONS" ]] || REGIONS="$HERE/HOUSE_Regions.dbf"
  [[ -f "$WORDS" ]] || WORDS="$WORDS_SHIPPED"
  mkdir -p "$logs"; cd "$APP/client"
  echo "Client mode: server $SERVER as $MEMBER (no local tables opened)"
  unset UIDEF_DBF_ROOT UIDEF_LMDB_ROOT
  UIDEF_DATA_ROOT="$ROOT" UIDEF_MENU="$menu" UIDEF_THEMES="$THEMES" UIDEF_PREFS="$PREFS" UIDEF_REGIONS="$REGIONS" UIDEF_WORDS="$WORDS" UIDEF_APPS="$APPS" UIDEF_APP="${row[App_ID]}" \
    UIDEF_SERVER="$SERVER" UIDEF_SERVER_MEMBER="$MEMBER" UIDEF_SERVER_TOKEN_FILE="$token" \
    exec "$EXE" > "$logs/${row[Program]}-$(date +%Y%m%d-%H%M%S).log" 2>&1
}

# An app with its own table definitions (tables/*.dts in its folder) builds its
# tables from them; the others copy theirs. tables.stamp in the copy says which
# definitions made it: a copy made from others, or from none, is moved aside once.
BUILD_TABLES="$(ls "$APP"/tables/*.dts 2>/dev/null | head -1 || true)"
# Such an app has nowhere else to keep its tables, so a server on this computer
# opens the copy: it is made with --server too. No other app needs one then.
MADE=""
if [[ -n "$SERVER" ]] && [[ -z "$BUILD_TABLES" || ! "$SERVER" =~ ^(127\.0\.0\.1|localhost): ]]; then start_client; fi
STAMP=""; [[ -z "$BUILD_TABLES" ]] || STAMP="$(cat "$APP"/tables/* | sha256sum | cut -d' ' -f1)"
if [[ -d "$DATA" ]] && [[ "$WHAT" == "--reset" || ( -n "$STAMP" && "$(cat "$DATA/tables.stamp" 2>/dev/null)" != "$STAMP" ) ]]; then
  [[ "$WHAT" == "--reset" ]] || echo "This app's tables have new definitions, so it gets a new copy."
  mv "$DATA" "$APP/data.old-$(date +%Y%m%d-%H%M%S)"
  echo "Old copy moved aside (not deleted)."
  "$HERE/clear_old_copy_indexes.sh" "$APP" || echo "WARNING: the indexes of the older copies were not removed"
fi
[[ "$WHAT" == "--copy" || -x "$EXE" ]] || { echo "${row[Program]} is not built at $EXE (set HOUSE_APP_BUILD)"; exit 1; }

# True when the app takes this file's table: every table, or the ones listed.
listed() { local t="${1##*/}"; [[ -z "${row[Table_List]}" || " ${row[Table_List]} " == *" ${t%.*} "* ]]; }

if [[ ! -d "$DBF" ]]; then
  # Rows a program makes: tables/make.py runs before there is a copy to build.
  if [[ -n "$BUILD_TABLES" && -f "$APP/tables/make.py" ]]; then
    python3 -I "$APP/tables/make.py" || { echo "STOP: the app's rows were not made; the reason is above."; exit 1; }
  fi
  echo "Making the app's data copy in $DATA"
  MADE=1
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
    all=("$DBF"/*.dbf); first="${all[0]}"   # not ls | head: ls can stop the script when head has left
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

# The app's menu and its colors are tables; a copy without them gets the shipped ones.
[[ -f "$MENU" ]] || cp "$SHIPPED" "$MENU"
[[ -f "$THEMES" ]] || cp "$HERE/HOUSE_Themes.dbf" "$THEMES"
# The lines of the Preferences window, for an app whose menu has it.
if [[ ! -f "$PREFS" ]] && grep -qai 'edit\.preferences' "$MENU"; then cp "$HERE/HOUSE_Prefs.dbf" "$PREFS"; fi
if [[ -n "${row[Region]:-}" && ! -f "$REGIONS" ]]; then cp "$HERE/HOUSE_Regions.dbf" "$REGIONS"; fi
# Its words in other languages: a newer table with more of them takes the older one's place, which is kept beside dbf/.
if [[ -n "$WORDS" ]] && [[ ! -f "$WORDS" || "$WORDS_SHIPPED" -nt "$WORDS" ]]; then
  if [[ -f "$WORDS" ]] && ! cmp -s "$WORDS_SHIPPED" "$WORDS"; then cp "$WORDS" "$DATA/${row[Words]}.before.dbf"; echo "The app's data copy has the new table of the app's own words."; fi
  cp "$WORDS_SHIPPED" "$WORDS"
fi
# An app with a region or a language needs a table of preferences with a line for it, which
# an older data copy does not have.
if [[ -f "$PREFS" ]] && { { [[ -n "${row[Region]:-}" ]] && ! grep -qa 'DATE_FORMAT' "$PREFS"; } || { [[ -n "${row[Language]:-}" ]] && ! grep -qa 'LANGUAGE' "$PREFS"; }; }; then
  cp "$HERE/HOUSE_Prefs.dbf" "$PREFS"; echo "The app's data copy has the new table of preferences."
fi
[[ -f "$REGIONS" ]] || REGIONS="$HERE/HOUSE_Regions.dbf"
[[ -f "$PREFS" ]] || PREFS="$HERE/HOUSE_Prefs.dbf"
said="$(check)" || echo "$said"
if [[ "$WHAT" == "--copy" ]]; then
  # The designed screens too: a page reads them from the same database.
  if [[ -n "${row[Screens]}" ]]; then for f in "$APP/screens/${row[Screens]}".*; do case "$f" in *.dbf|*.dtx) cp "$f" "$DBF"/ ;; esac; done; fi
  echo "The copy is in $DATA"; exit 0
fi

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

if [[ -n "$SERVER" ]]; then
  if [[ -n "$MADE" ]]; then
    echo "These tables are new. The server on this computer finds them by this line in its sqld.json, under databases (then restart it):"
    echo "    \"${SERVER#*/}\": { \"path\": \"$DBF\", \"access\": \"read_write\", \"lmdb\": \"$DATA\" }"
  fi
  start_client
fi
mkdir -p "$DATA/logs"
cd "$DATA"
unset UIDEF_SERVER UIDEF_SERVER_MEMBER UIDEF_SERVER_TOKEN_FILE
# For an app with input forms (Work): what runs work/work.py, and what writes its tables.
export UIDEF_PYTHON="${UIDEF_PYTHON:-python3}" UIDEF_ENGINE="$CLI"
UIDEF_DATA_ROOT="$ROOT" UIDEF_DBF_ROOT="$DBF" UIDEF_LMDB_ROOT="$DATA" UIDEF_MENU="$MENU" UIDEF_THEMES="$THEMES" UIDEF_PREFS="$PREFS" UIDEF_REGIONS="$REGIONS" UIDEF_WORDS="$WORDS" \
  UIDEF_APPS="$APPS" UIDEF_APP="${row[App_ID]}" exec "$EXE" > "$DATA/logs/${row[Program]}-$(date +%Y%m%d-%H%M%S).log" 2>&1
