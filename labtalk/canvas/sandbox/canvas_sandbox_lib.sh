#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: labtalk.lms
# layer: helper
# owns: shared helpers for the two Canvas test-site scripts (AIF-198)
# project: project.x64base.runtime
# lane: canvas_command
# owner: member.derald
# status: candidate
# entry: sourced by canvas_sandbox.sh (2019 image) and canvas_current.sh (current build)
#
# Sourced, never run. The caller sets TAG (message prefix) before sourcing.

die() { echo "$TAG: STOP: $*" >&2; exit 1; }
say() { echo "$TAG: $*"; }

require_loopback_bind() {  # $1 = host:port
  case "${1%%:*}" in
    127.0.0.1|localhost) ;;
    *) die "the bind address must stay on 127.0.0.1 (got $1)" ;;
  esac
}

need_docker() {
  command -v docker >/dev/null || die "docker not found. In WSL install Docker Engine (or enable Docker Desktop WSL integration), then retry."
  docker info >/dev/null 2>&1 || die "docker is installed but the daemon is not reachable (is it running? is this user in the docker group?)"
  docker compose version >/dev/null 2>&1 || die "the docker compose plugin is missing"
}

make_admin_pass() {  # $1 = file; generated once, 0600, never printed
  [ -s "$1" ] && return 0
  mkdir -p "$(dirname "$1")"
  ( umask 077; head -c 18 /dev/urandom | base64 | tr -dc 'A-Za-z0-9' > "$1" )
  say "generated the sandbox admin password in $1 (admin@example.invalid)"
}

write_secret_file() {  # $1 = target path; content on stdin; never echoed
  mkdir -p "$(dirname "$1")"
  ( umask 077; cat > "$1" )
  chmod 600 "$1" 2>/dev/null || true
}

# The folders CANVAS reads tokens from: ~/.local/share/x64base/canvas, and
# under WSL also the Windows user's %LOCALAPPDATA%\x64base\canvas.
token_dirs() {
  echo "$HOME/.local/share/x64base/canvas"
  if command -v cmd.exe >/dev/null 2>&1 && command -v wslpath >/dev/null 2>&1; then
    local la
    la="$(cd /mnt/c 2>/dev/null; cmd.exe /c 'echo %LOCALAPPDATA%' 2>/dev/null | tr -d '\r')"
    if [ -n "$la" ] && [ "$la" != "%LOCALAPPDATA%" ]; then echo "$(wslpath -u "$la")/x64base/canvas"; fi
  fi
}

# $1 = seed output (holds TOKEN= and EXPIRES= lines), $2 = slug, $3 = site URL.
# Writes the token only to 0600 files; prints where, never the value.
store_seed_token() {
  local out="$1" slug="$2" site="$3" tok exp d
  printf '%s\n' "$out" | grep '^SEED:' || true
  tok="$(printf '%s\n' "$out" | sed -n 's/^TOKEN=//p' | head -1)"
  exp="$(printf '%s\n' "$out" | sed -n 's/^EXPIRES=//p' | head -1)"
  [ -n "$tok" ] || die "no token came back from the seed"
  while IFS= read -r d; do
    printf '%s' "$tok" | write_secret_file "$d/$slug.token"
    printf '%s\n' "$exp" | write_secret_file "$d/$slug.expires"
    say "token for the fake student written to $d/$slug.token (expires $exp)"
  done < <(token_dirs)
  tok=""
  say "next: CANVAS SITE $site   then   CANVAS PROBE"
}

# $1 = devkey output (CLIENT_ID=, optional SECRET=, STUDENT_PASS= lines),
# $2 = slug, $3 = site URL, $4 = folder for the student password.
# Writes <slug>.client (JSON), <slug>.secret (0600, confidential keys only)
# where CANVAS reads them, as CANVAS CLIENT SET would, and the fake student's
# password to $4/student1.pass (0600). Prints where, never a value. (AIF-198 C4)
store_devkey() {
  local out="$1" slug="$2" site="$3" passdir="$4" cid sec pw d
  printf '%s\n' "$out" | grep '^SEED:' || true
  cid="$(printf '%s\n' "$out" | sed -n 's/^CLIENT_ID=//p' | head -1)"
  sec="$(printf '%s\n' "$out" | sed -n 's/^SECRET=//p' | head -1)"
  pw="$(printf '%s\n' "$out" | sed -n 's/^STUDENT_PASS=//p' | head -1)"
  [ -n "$cid" ] || die "no developer key came back"
  while IFS= read -r d; do
    mkdir -p "$d"
    printf '{"client_id": "%s", "port": 0}\n' "$cid" > "$d/$slug.client"
    if [ -n "$sec" ]; then
      printf '%s' "$sec" | write_secret_file "$d/$slug.secret"
      say "client $cid and its secret written to $d/$slug.client and $slug.secret"
    else
      rm -f "$d/$slug.secret"
      say "client $cid (public key, no secret) written to $d/$slug.client"
    fi
  done < <(token_dirs)
  printf '%s' "$pw" | write_secret_file "$passdir/student1.pass"
  say "fake student cnv_student1's new password written to $passdir/student1.pass"
  sec=""; pw=""
  say "next: CANVAS SITE $site   then   CANVAS LOGIN   (sign in as cnv_student1, then Authorize)"
}
