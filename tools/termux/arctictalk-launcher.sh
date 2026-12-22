#!/data/data/com.termux/files/usr/bin/bash
# arctictalk-launcher.sh -- the `arctictalk` command: start DotTalk++ straight into
# the ArcticTalk TUI (the Turbo Vision build) on Termux. Alt-X leaves ArcticTalk.
# Install:  cp tools/termux/arctictalk-launcher.sh $PREFIX/bin/arctictalk && chmod +x $PREFIX/bin/arctictalk
#
# Runs ~/dottalkpp/bin/dottalkpp-tv over ~/dottalkpp/data (override with DOTTALKPP_HOME),
# with the same TALK model choice as the dottalkpp command (dottalkpp-launcher.sh).
# Setup: docs/getting-started/ANDROID_TERMUX_QUICKSTART.md, "ArcticTalk".

TUNNEL_PORT="${DOTTALK_TALK_TUNNEL_PORT:-11435}"
if [ -z "$DOTTALK_TALK_PORT" ] && curl -s -m 2 "http://127.0.0.1:${TUNNEL_PORT}/api/version" >/dev/null 2>&1; then
  export DOTTALK_TALK_PORT="$TUNNEL_PORT"
  export DOTTALK_TALK_MODEL="${DOTTALK_TALK_MODEL:-qwen3:8b}"
else
  export DOTTALK_TALK_MODEL="${DOTTALK_TALK_MODEL:-llama3.2:1b}"
fi

R="${DOTTALKPP_HOME:-$HOME/dottalkpp}"
cd "$R/data" || { echo "no runtime at $R" >&2; exit 1; }
[ -f "$R/bin/arctictalk.dts" ] || echo "ARCTICTALK" > "$R/bin/arctictalk.dts"
exec "$R/bin/dottalkpp-tv" --script "$R/bin/arctictalk.dts" "$@"
