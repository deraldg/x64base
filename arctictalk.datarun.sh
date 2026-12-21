#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: launcher
# layer: launcher
# owns: WSL launcher that runs the ArcticTalk DotScript (dottalkpp/data/scripts/arctictalk.dts) through datarun_wsl.sh
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: bash ./arctictalk.datarun.sh
# invoked_by: manual
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SCRIPT="${ROOT}/dottalkpp/data/scripts/arctictalk.dts"

if [[ ! -f "${SCRIPT}" ]]; then
  echo "ERROR: ArcticTalk DotScript not found: ${SCRIPT}" >&2
  exit 1
fi

exec bash "${ROOT}/datarun_wsl.sh" --script "${SCRIPT}" "$@"
