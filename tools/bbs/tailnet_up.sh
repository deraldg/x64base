#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: joining a cloud session to the owner's tailnet in userspace (relay route 5)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: bash tools/bbs/tailnet_up.sh up|status|down
# invoked_by: a cloud Claude thread that needs the BBS without Remote Control
#
# A cloud container has no TUN device and reaches the internet only through the
# agent proxy, so tailscaled runs with --tun=userspace-networking and offers a
# SOCKS5 server on 127.0.0.1:1055. bbs_wire.py uses it when X64BASE_BBS_SOCKS5 is
# set; the SOCKS5 server also resolves MagicDNS names (grimwood).
#
# Needs, from the owner (docs/maintenance/X64BASE_MCP_SERVER_V1.md, "Route 5"):
#   TS_AUTHKEY  an EPHEMERAL, pre-approved auth key tagged tag:x64-agent
#               (environment variable of the cloud environment; never in the tree)
#   hosts       pkgs.tailscale.com, controlplane.tailscale.com, login.tailscale.com
#               and the DERP relay hosts, allowed in the environment's network
# The tailnet policy must let tag:x64-agent reach only grimwood:8765.
set -euo pipefail

BASE="${X64BASE_TAILNET_DIR:-$HOME/.cache/x64base-tailnet}"
SOCK="$BASE/tailscaled.sock"
SOCKS="${X64BASE_TAILNET_SOCKS5:-127.0.0.1:1055}"
TS() { "$BASE/bin/tailscale" --socket="$SOCK" "$@"; }

install_ts() {
  [ -x "$BASE/bin/tailscaled" ] && return 0
  mkdir -p "$BASE/bin" "$BASE/dl"
  curl -fsSL -o "$BASE/dl/ts.tgz" "https://pkgs.tailscale.com/stable/tailscale_latest_amd64.tgz"
  tar -xzf "$BASE/dl/ts.tgz" -C "$BASE/dl"
  cp "$BASE"/dl/tailscale_*_amd64/tailscale "$BASE"/dl/tailscale_*_amd64/tailscaled "$BASE/bin/"
}

case "${1:-status}" in
  up)
    if [ -z "${TS_AUTHKEY:-}" ]; then
      echo "tailnet: STOP -- TS_AUTHKEY is not set (the owner adds it to the cloud environment)"; exit 2
    fi
    install_ts
    mkdir -p "$BASE/state"
    if ! TS status >/dev/null 2>&1 && ! pgrep -f "tailscaled.*$SOCK" >/dev/null; then
      SSL_CERT_FILE="${SSL_CERT_FILE:-$HOME/.ccr/ca-bundle.crt}" nohup "$BASE/bin/tailscaled" \
        --tun=userspace-networking --socks5-server="$SOCKS" --no-logs-no-support \
        --statedir="$BASE/state" --socket="$SOCK" >"$BASE/tailscaled.log" 2>&1 &
      for _ in $(seq 1 20); do [ -S "$SOCK" ] && break; sleep 0.5; done
    fi
    TS up --auth-key="$TS_AUTHKEY" --hostname="claude-cloud-$(hostname | tr -cd 'a-z0-9-' | cut -c1-20)" \
      --accept-dns=false --timeout=60s
    TS status | head -5
    echo "tailnet: up. export X64BASE_BBS_SOCKS5=$SOCKS X64BASE_BBS_HOST=grimwood"
    ;;
  status)
    if [ -S "$SOCK" ]; then TS status | head -10; else echo "tailnet: not running"; fi
    ;;
  down)
    if [ -S "$SOCK" ]; then TS logout || true; fi
    pkill -f "tailscaled.*$SOCK" || true
    echo "tailnet: down (ephemeral node removed from the tailnet)"
    ;;
  *) echo "usage: tailnet_up.sh up|status|down"; exit 2 ;;
esac
