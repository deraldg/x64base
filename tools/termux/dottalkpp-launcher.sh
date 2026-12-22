#!/data/data/com.termux/files/usr/bin/bash
# dottalkpp-launcher.sh -- the `dottalkpp` command for a standalone runtime on Termux.
# Install:  cp tools/termux/dottalkpp-launcher.sh $PREFIX/bin/dottalkpp && chmod +x $PREFIX/bin/dottalkpp
#
# Runs ~/dottalkpp/bin/dottalkpp over ~/dottalkpp/data (override with DOTTALKPP_HOME).
# Picks the model server for TALK (docs/manuals/user/talk-on-android.md):
#   - a PC's Ollama, when a talk-tunnel answers on 127.0.0.1:11435 -> PC model (qwen3:8b)
#   - otherwise the phone's own Ollama on 127.0.0.1:11434      -> small model (llama3.2:1b)
# DOTTALK_TALK_PORT and DOTTALK_TALK_MODEL set by hand always win.

TUNNEL_PORT="${DOTTALK_TALK_TUNNEL_PORT:-11435}"
if [ -z "$DOTTALK_TALK_PORT" ] && curl -s -m 2 "http://127.0.0.1:${TUNNEL_PORT}/api/version" >/dev/null 2>&1; then
  export DOTTALK_TALK_PORT="$TUNNEL_PORT"
  export DOTTALK_TALK_MODEL="${DOTTALK_TALK_MODEL:-qwen3:8b}"
else
  export DOTTALK_TALK_MODEL="${DOTTALK_TALK_MODEL:-llama3.2:1b}"
fi

R="${DOTTALKPP_HOME:-$HOME/dottalkpp}"
cd "$R/data" || { echo "no runtime at $R" >&2; exit 1; }
exec "$R/bin/dottalkpp" "$@"
