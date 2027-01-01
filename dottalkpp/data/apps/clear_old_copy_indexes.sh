#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: freeing the space that an app's older set-aside copies take, without losing their tables (Linux)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: dottalkpp/data/apps/clear_old_copy_indexes.sh <the app's folder>
# invoked_by: start_house_app.sh, after it set a copy aside
#
# The newest data.old-<stamp> is kept whole; the older ones lose their index folders and
# keep their tables. The rules and the reasons are in Clear-OldCopyIndexes.ps1.
set -euo pipefail
shopt -s nullglob dotglob
APP="${1:?the folder of the app}"
D='[0-9]'
copies=("$APP"/data.old-$D$D$D$D$D$D$D$D-$D$D$D$D$D$D)   # a glob sorts by name, so the newest is last
for ((i = 0; i < ${#copies[@]} - 1; ++i)); do
  copy="${copies[i]}"
  [[ -d "$copy" && ! -L "$copy" ]] || continue
  removed=0
  for index in "$copy"/*.cdx.d; do
    [[ -d "$index" && ! -L "$index" ]] || continue
    for f in "$index"/*; do
      case "${f##*/}" in data.mdb|lock.mdb) [[ -f "$f" && ! -L "$f" ]] || continue 2 ;; *) continue 2 ;; esac
    done
    if rm -f -- "$index/data.mdb" "$index/lock.mdb" && rmdir -- "$index"; then removed=$((removed + 1))
    else echo "WARNING: an old index could not be removed: $index"; fi
  done
  (( removed == 0 )) || echo "Indexes of an older copy removed ($removed); its tables are kept: $copy"
done
