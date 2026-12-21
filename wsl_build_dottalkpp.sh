#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: build
# layer: build
# owns: compatibility name for the checkout-relative WSL builder; forwards to wslbuild.sh
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: bash ./wsl_build_dottalkpp.sh
# invoked_by: manual
# Compatibility entrypoint for the maintained checkout-relative WSL builder.
#
# The former implementation embedded one workstation's development path,
# deleted that checkout's build directory, and temporarily replaced vcpkg.json.
# Those behaviors made the script invalid in publication staging and unsafe
# after interruption.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "NOTE: wsl_build_dottalkpp.sh is a compatibility name; using wslbuild.sh." >&2
exec "$ROOT/wslbuild.sh" "$@"
