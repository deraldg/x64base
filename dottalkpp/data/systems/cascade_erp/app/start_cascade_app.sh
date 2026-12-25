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
# The Cascade app is the row named cascade in dottalkpp/data/apps/HOUSE_Apps;
# start_house_app.sh there holds the logic. CASCADE_APP_BUILD names the build
# folder (default build-wb).
set -euo pipefail
what="${1:-}"
[[ "$what" != "--check-menu" ]] || what="--check"
exec "$(cd "$(dirname "$0")/../../../apps" && pwd)/start_house_app.sh" cascade ${what:+"$what"}
