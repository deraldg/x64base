#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: labtalk.lms
# layer: helper
# owns: local Canvas LMS test site for the CANVAS command (AIF-198 slice C2b, ruling CV-l)
# project: project.x64base.runtime
# lane: canvas_command
# owner: member.derald
# status: candidate
# entry: bash labtalk/canvas/sandbox/canvas_sandbox.sh up|seed|token|status|stop|down
#
# Runs Instructure's published canvas-lms image (AGPL-3.0) with Postgres and
# Redis, bound to 127.0.0.1 only, FAKE data only. All state (the database
# volume, the generated admin password) lives OUTSIDE the repo: Docker volume
# x64base_canvas_pgdata and $SANDBOX_DIR.
#
# The image is instructure/canvas-lms:stable pinned by digest; it was built
# 2019-06-05 (Ruby 2.4). The current canvas-lms Docker build needs hosts the
# cloud container blocks (nodesource, postgresql.org, a Launchpad PPA), so the
# owner chose this image now and a current-build script later (2026-12-13 PT).
# The read endpoints CANVAS calls all exist in this version.
#
#   up      pull pinned images, start postgres + redis, create and set up the
#           database on first run (a few minutes), start web + jobs, wait
#   seed    fake courses CNV101 + CNV103, a teacher, two students (idempotent)
#   token   seed, then mint a 60-day token for the fake student cnv_student1 and
#           write it ONLY to 0600 files outside the repo:
#           ~/.local/share/x64base/canvas/<slug>.token (+ .expires) and, under
#           WSL, the Windows user's %LOCALAPPDATA%\x64base\canvas\ (same names)
#           Then: CANVAS SITE http://localhost:8791 ; CANVAS PROBE
#   status  containers, HTTP code of the login page
#   stop    stop containers, keep them (the site survives)
#   down    remove containers AND the database volume (re-run up)
set -euo pipefail

SANDBOX_DIR="${X64BASE_CANVAS_SANDBOX:-$HOME/.x64base/canvas-sandbox}"
BIND="${X64BASE_CANVAS_BIND:-127.0.0.1:8791}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMPOSE="$HERE/canvas_sandbox.compose.yml"
PORT="${BIND##*:}"
SITE="http://localhost:$PORT"
SLUG="localhost-$PORT"
PASSFILE="$SANDBOX_DIR/admin.pass"
IMAGES="instructure/canvas-lms@sha256:aab58635a8fab7e62f9fc796557599855d826c838368ac27ebf0ba8d77ec3c90 postgres:11 redis:6-alpine"

export X64BASE_CANVAS_BIND="$BIND"

die() { echo "canvas-sandbox: STOP: $*" >&2; exit 1; }
say() { echo "canvas-sandbox: $*"; }

case "${BIND%%:*}" in
  127.0.0.1|localhost) ;;
  *) die "X64BASE_CANVAS_BIND must stay on 127.0.0.1 (got $BIND)" ;;
esac

need() {
  command -v docker >/dev/null || die "docker not found. In WSL install Docker Engine (or enable Docker Desktop WSL integration), then retry."
  docker info >/dev/null 2>&1 || die "docker is installed but the daemon is not reachable (is it running? is this user in the docker group?)"
  docker compose version >/dev/null 2>&1 || die "the docker compose plugin is missing"
}

dc() { X64BASE_CANVAS_ADMIN_PASS="$(cat "$PASSFILE" 2>/dev/null || true)" docker compose -f "$COMPOSE" "$@"; }

need_images() {
  local img missing=0
  for img in $IMAGES; do docker image inspect "$img" >/dev/null 2>&1 || missing=1; done
  [ "$missing" = 0 ] && return 0
  say "pulling images (canvas-lms is about 6 GB; Docker Hub may answer 429 once -- wait a minute and re-run)"
  for img in $IMAGES; do
    docker image inspect "$img" >/dev/null 2>&1 || docker pull "$img" || die "pull failed for $img. Under WSL on Grimwood the first pull needs NET EGRESS OPEN."
  done
}

running() { [ -n "$(dc ps -q --status running web 2>/dev/null)" ]; }
require_running() { running || die "the sandbox is not running. Run: $0 up"; }

http_code() { curl -s -o /dev/null -m 30 -w '%{http_code}' "$SITE/login/canvas" 2>/dev/null || true; }

database_ready() {
  dc exec -T postgres psql -U postgres -d canvas -tAc "select 1 from pg_tables where tablename = 'users'" 2>/dev/null | grep -q 1
}

rails_runner() {  # $1 = path inside the container; extra env as -e NAME=VALUE before it
  dc exec -T "${@:1:$#-1}" web bash -c "cd /usr/src/app && bundle exec rails runner ${!#}" 2>/dev/null
}

cmd_up() {
  need; need_images
  mkdir -p "$SANDBOX_DIR"
  if [ ! -s "$PASSFILE" ]; then
    ( umask 077; head -c 18 /dev/urandom | base64 | tr -dc 'A-Za-z0-9' > "$PASSFILE" )
    say "generated the sandbox admin password in $PASSFILE (admin@example.invalid)"
  fi
  dc up -d postgres redis
  local i
  for i in $(seq 1 30); do dc exec -T postgres pg_isready -U postgres >/dev/null 2>&1 && break; sleep 2; done
  if database_ready; then
    say "database already set up"
  else
    dc exec -T postgres psql -U postgres -tAc "select 1 from pg_database where datname = 'canvas'" | grep -q 1 ||
      dc exec -T postgres createdb -U postgres canvas
    say "setting up the canvas database (first run only; a few minutes)"
    dc run --rm --entrypoint bash web -c \
      'cd /usr/src/app && cp docker-compose/config/*.yml config/ && bundle exec rake db:initial_setup' \
      > "$SANDBOX_DIR/initial_setup.log" 2>&1 || die "db:initial_setup failed; see $SANDBOX_DIR/initial_setup.log"
  fi
  dc up -d web jobs
  say "waiting for $SITE (Passenger starts Rails on the first request; up to 5 minutes)"
  for i in $(seq 1 30); do [ "$(http_code)" = 200 ] && break; sleep 10; done
  [ "$(http_code)" = 200 ] || die "web did not answer 200 at $SITE/login/canvas (see: docker compose -f $COMPOSE logs web)"
  say "UP: $SITE (canvas-lms 2019 image, fake data only)"
}

cmd_seed() {
  need; require_running
  dc cp "$HERE/seed_canvas_sandbox.rb" web:/tmp/seed_canvas_sandbox.rb >/dev/null
  rails_runner /tmp/seed_canvas_sandbox.rb | grep '^SEED:' || die "seed failed"
}

write_secret_file() {  # $1 = target path; content on stdin; never echoed
  mkdir -p "$(dirname "$1")"
  ( umask 077; cat > "$1" )
  chmod 600 "$1" 2>/dev/null || true
}

cmd_token() {
  need; require_running
  dc cp "$HERE/seed_canvas_sandbox.rb" web:/tmp/seed_canvas_sandbox.rb >/dev/null
  local out tok exp dirs d
  out="$(rails_runner -e SEED_PRINT_TOKEN=1 /tmp/seed_canvas_sandbox.rb)"
  printf '%s\n' "$out" | grep '^SEED:' || true
  tok="$(printf '%s\n' "$out" | sed -n 's/^TOKEN=//p' | head -1)"
  exp="$(printf '%s\n' "$out" | sed -n 's/^EXPIRES=//p' | head -1)"
  out=""
  [ -n "$tok" ] || die "no token came back from the seed"
  dirs="$HOME/.local/share/x64base/canvas"
  if command -v cmd.exe >/dev/null 2>&1 && command -v wslpath >/dev/null 2>&1; then
    local la
    la="$(cd /mnt/c 2>/dev/null; cmd.exe /c 'echo %LOCALAPPDATA%' 2>/dev/null | tr -d '\r')"
    if [ -n "$la" ] && [ "$la" != "%LOCALAPPDATA%" ]; then dirs="$dirs
$(wslpath -u "$la")/x64base/canvas"; fi
  fi
  while IFS= read -r d; do
    printf '%s' "$tok" | write_secret_file "$d/$SLUG.token"
    printf '%s\n' "$exp" | write_secret_file "$d/$SLUG.expires"
    say "token for the fake student written to $d/$SLUG.token (expires $exp)"
  done <<< "$dirs"
  tok=""
  say "next: CANVAS SITE $SITE   then   CANVAS PROBE"
}

cmd_status() {
  need
  dc ps --format '{{.Service}} {{.State}} {{.Status}}' 2>/dev/null || true
  if running; then
    say "web: HTTP $(http_code) at $SITE/login/canvas"
  else
    say "containers not running -- run: $0 up"
  fi
}

case "${1:-}" in
  up)     cmd_up ;;
  seed)   cmd_seed ;;
  token)  cmd_token ;;
  status) cmd_status ;;
  stop)   need; dc stop ;;
  down)   need; dc down -v ;;
  *) echo "usage: $0 up|seed|token|status|stop|down" >&2; exit 2 ;;
esac
