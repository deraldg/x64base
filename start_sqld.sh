#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: sqld
# layer: launcher
# owns: start, stop, restart and status of the SQL server x64base_sqld on Linux
# project: project.x64base.odbc
# lane: AIF-196
# owner: member.derald
# status: candidate
# entry: ./start_sqld.sh start|stop|restart|status [--config <sqld.json>] [--exe <path>]
# invoked_by: manual
# start_sqld.sh -- the Linux twin of start_sqld.ps1 (docs/contracts/X64BASE_SQLD_SERVER_V1.md
# section 7). start runs the listener detached (setsid, so it outlives this shell) and keeps
# its pid in <config dir>/tmp/sqld/sqld.pid; stop sends SIGTERM (the listener tells its
# workers, waits, and exits; an open write transaction rolls back) and kills only after
# the grace period. For a boot service use tools/sqld/x64base-sqld.service (systemd).
set -euo pipefail

action="${1:-}"; shift || true
root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
config="$root/dottalkpp/data/sqld.json"
exe=""
grace=20
while [ $# -gt 0 ]; do
  case "$1" in
    --config) config="$2"; shift 2 ;;
    --exe)    exe="$2"; shift 2 ;;
    --grace)  grace="$2"; shift 2 ;;
    *) echo "start_sqld.sh: unknown option $1" >&2; exit 2 ;;
  esac
done
case "$action" in start|stop|restart|status) ;; *)
  echo "usage: ./start_sqld.sh start|stop|restart|status [--config <sqld.json>] [--exe <path>] [--grace <s>]" >&2; exit 2 ;;
esac

[ -f "$config" ] || { echo "No server config at $config. Copy tools/sqld/sqld.example.json there and edit the paths." >&2; exit 1; }
config="$(cd "$(dirname "$config")" && pwd)/$(basename "$config")"
piddir="$(dirname "$config")/tmp/sqld"
pidfile="$piddir/sqld.pid"
# listen.port and log from the config; // comments are allowed, so strip them outside strings.
read_cfg() {
  python3 - "$config" "$1" <<'PY'
import json, sys
t = open(sys.argv[1], encoding="utf-8").read(); out = []; i = 0; s = False; e = False
while i < len(t):
    c = t[i]
    if s:
        out.append(c)
        if e: e = False
        elif c == "\\": e = True
        elif c == '"': s = False
        i += 1; continue
    if c == '"': s = True; out.append(c); i += 1; continue
    if t.startswith("//", i):
        while i < len(t) and t[i] != "\n": i += 1
        continue
    out.append(c); i += 1
cfg = json.loads("".join(out))
print(cfg.get("listen", {}).get("port", 8766) if sys.argv[2] == "port" else cfg.get("log", ""))
PY
}
port="$(read_cfg port)"
log="$(read_cfg log)"

find_exe() {
  if [ -n "$exe" ]; then [ -x "$exe" ] || { echo "Exe not found: $exe" >&2; exit 1; }; echo "$exe"; return; fi
  local best
  best="$(ls -t "$root"/build*/x64base_sqld "$root"/build*/*/x64base_sqld 2>/dev/null | head -n 1 || true)"
  [ -n "$best" ] || { echo "No x64base_sqld under $root/build*. Build it: cmake --build build --target x64base_sqld" >&2; exit 1; }
  echo "$best"
}
running_pid() {
  local p
  if [ -f "$pidfile" ]; then
    p="$(cat "$pidfile")"
    if kill -0 "$p" 2>/dev/null && grep -q x64base_sqld "/proc/$p/cmdline" 2>/dev/null; then echo "$p"; return 0; fi
  fi
  listener_pid
}
# Asks the kernel's socket table, not the server: a test connection would start a worker.
# (/proc/net/tcp: local address hex ip:port, state 0A = LISTEN; no ss/netstat needed.)
listening() {
  local hex; hex="$(printf '%04X' "$port")"
  awk -v p=":$hex" 'NR > 1 && $4 == "0A" && substr($2, length($2) - 4) == p { found = 1 } END { exit !found }' $(ls /proc/net/tcp /proc/net/tcp6 2>/dev/null)
}
# The listener for THIS config: an x64base_sqld whose arguments are exactly --config <config>.
listener_pid() {
  local p
  for p in $(pgrep -x x64base_sqld 2>/dev/null); do
    if tr '\0' '\n' < "/proc/$p/cmdline" 2>/dev/null | grep -qx -- "--worker"; then continue; fi
    if tr '\0' '\n' < "/proc/$p/cmdline" 2>/dev/null | grep -qxF -- "$config"; then echo "$p"; return 0; fi
  done
  return 1
}
tail_log() { [ -n "$log" ] && [ -f "$log" ] && { echo "Last ${1:-5} log lines ($log):"; tail -n "${1:-5}" "$log" | sed 's/^/  /'; } || true; }

do_start() {
  if p="$(running_pid)"; then echo "x64base_sqld is already running for $config: pid $p."; return 0; fi
  if listening; then echo "Port $port is already in use by another process; change listen.port in $config." >&2; exit 1; fi
  local bin; bin="$(find_exe)"
  mkdir -p "$piddir"
  ( cd "$(dirname "$config")" && setsid nohup "$bin" --config "$config" >>"$piddir/sqld.console.log" 2>&1 < /dev/null & )
  # setsid may fork, so $! is not the listener: find it by its command line.
  local p=""
  for _ in $(seq 1 60); do
    [ -z "$p" ] && p="$(listener_pid || true)"
    [ -n "$p" ] && listening && break
    sleep 0.25
  done
  if [ -z "$p" ]; then tail_log 10; echo "x64base_sqld exited during start; see its log above and $piddir/sqld.console.log." >&2; exit 1; fi
  echo "$p" > "$pidfile"
  listening || { echo "x64base_sqld (pid $p) is running but port $port is not listening after 15 s." >&2; exit 1; }
  echo "x64base_sqld started: pid $p, 127.0.0.1:$port, config $config"
  echo "  exe $bin"
  [ -n "$log" ] && echo "  log $log" || true
}
do_stop() {
  local p
  if ! p="$(running_pid)"; then echo "x64base_sqld is not running for $config."; rm -f "$pidfile"; return 0; fi
  kill -TERM "$p"
  echo "Asked x64base_sqld pid $p to stop (SIGTERM)."
  for _ in $(seq 1 $((grace * 4))); do kill -0 "$p" 2>/dev/null || break; sleep 0.25; done
  if kill -0 "$p" 2>/dev/null; then
    echo "Killing x64base_sqld pid $p and its workers."
    pkill -KILL -P "$p" 2>/dev/null || true
    kill -KILL "$p" 2>/dev/null || true
  else
    echo "x64base_sqld pid $p stopped."
  fi
  rm -f "$pidfile"
  tail_log 3
}
do_status() {
  echo "Config : $config"
  echo "Port   : 127.0.0.1:$port listening=$(listening && echo yes || echo no)"
  local bin; bin="$(find_exe 2>/dev/null || echo '(none built)')"
  echo "Exe    : $bin"
  if p="$(running_pid)"; then
    local workers; workers="$(pgrep -P "$p" 2>/dev/null | wc -l)"
    echo "Server : pid $p, started $(ps -o lstart= -p "$p"), workers $workers"
    local running_exe; running_exe="$(readlink -f "/proc/$p/exe" 2>/dev/null || true)"
    case "$running_exe" in *"(deleted)") echo "  STALE: the exe was replaced since the server started. ./start_sqld.sh restart" ;; esac
    if [ -n "$running_exe" ] && [ -f "$running_exe" ] && [ "$running_exe" -nt "/proc/$p" ]; then
      echo "  STALE: the exe on disk is newer than the running server. ./start_sqld.sh restart"
    fi
  else
    echo "Server : not running"
  fi
  tail_log 5
}

case "$action" in
  start) do_start ;;
  stop) do_stop ;;
  restart) do_stop; do_start ;;
  status) do_status ;;
esac
