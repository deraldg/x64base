#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: Linux entry point for a solution: one file in, checked, tried, and its app opened (solution.run.ps1 on Windows)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: ./solution.run.sh [<name>] [--check | --reset | --draw | --as <person> | --send | --to-me] | --look <file> [--separator semicolon] [--encoding windows-1252] [--table Books]
# invoked_by: manual
#
# With no name it lists the solutions. --look shows what a customer's old file holds, and writes nothing. --check does everything but open the app.
# --draw draws the diagrams from solution.yaml, opens them in the browser, and needs no build. --as opens it as that person, without a sign-in; only an app with
# practice: yes allows it. --send shows each letter in the outbox of the app and sends the ones you say yes to; --to-me is a trial, to your own mailbox. The programs are the ones of start_house_app.sh, in build-wb or where HOUSE_APP_BUILD says.
set -euo pipefail
REPO="$(cd "$(dirname "$0")" && pwd)"
SOLUTIONS="$REPO/dottalkpp/data/systems/solutions"
[[ $# -gt 0 ]] || { python3 -I "$SOLUTIONS/solution.py"; echo "Start one with: ./solution.run.sh <its name>"; exit 0; }
[[ "$1" != "--look" ]] || exec python3 -I "$SOLUTIONS/solution.py" "$@"
NAME="$1"; WHAT="${2:-}"
case "$WHAT" in ""|--check|--reset|--draw|--as|--send|--to-me) ;; *) echo "unknown option $WHAT"; exit 2 ;; esac
if [[ "$WHAT" == "--draw" ]]; then
  python3 -I "$SOLUTIONS/solution.py" "$NAME" --draw
  if command -v xdg-open >/dev/null; then xdg-open "$SOLUTIONS/$NAME/app/diagrams.html"; fi
  exit 0
fi
if [[ "$WHAT" == "--send" || "$WHAT" == "--to-me" ]]; then
  exec python3 -I "$SOLUTIONS/solution.py" "$NAME" --engine "${HOUSE_APP_BUILD:-$REPO/build-wb}/src/dottalkpp" "$WHAT"
fi
export SOLUTION_AS=""
if [[ "$WHAT" == "--as" ]]; then
  SOLUTION_AS="${3:?--as needs the number of a person, such as P2}"; WHAT=""
fi
if ! python3 -I "$SOLUTIONS/solution.py" "$NAME" --engine "${HOUSE_APP_BUILD:-$REPO/build-wb}/src/dottalkpp" ${SOLUTION_AS:+--as "$SOLUTION_AS"}; then
  [[ "$WHAT" == "--check" ]] || echo "The app is not opened until this is right."
  exit 1
fi
[[ "$WHAT" != "--check" ]] || exit 0
export HOUSE_APPS_TABLE="$SOLUTIONS/$NAME/app/HOUSE_Apps.dbf"
exec "$REPO/dottalkpp/data/apps/start_house_app.sh" "$NAME" ${WHAT:+"$WHAT"}
