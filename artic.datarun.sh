#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: launcher
# layer: launcher
# owns: short alias for arctictalk.datarun.sh
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: bash ./artic.datarun.sh
# invoked_by: manual
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec bash "${ROOT}/arctictalk.datarun.sh" "$@"
