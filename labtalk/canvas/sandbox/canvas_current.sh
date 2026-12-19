#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: labtalk.lms
# layer: helper
# owns: local Canvas LMS test site from the CURRENT canvas-lms source (AIF-198, owner choice 2026-12-13)
# project: project.x64base.runtime
# lane: canvas_command
# owner: member.derald
# status: candidate
# entry: bash labtalk/canvas/sandbox/canvas_current.sh fetch|build|up|seed|token|devkey|status|stop|down
#
# The second Canvas test site. canvas_sandbox.sh runs Instructure's 2019
# published image; this one builds canvas-lms from a pinned CURRENT release
# with canvas-lms's own Docker development setup (docker-compose.yml +
# config/docker-compose.override.yml.example, doc/docker/developing_with_docker.md).
# Owner choice 2026-12-13 PT ("Both: 2019 now, current later"). It is meant
# for Grimwood WSL: the build needs hosts (deb.nodesource.com,
# apt.postgresql.org, rubygems, the npm registry) that the cloud container
# cannot reach, so under WSL run NET EGRESS OPEN first.
#
# canvas-lms is AGPL-3.0. The source is cloned OUTSIDE the repo; nothing of it
# is copied into this tree. FAKE data only, bound to 127.0.0.1:8792 only, so it
# can run beside the 2019 site on 8791. All state lives outside the repo: the
# clone and admin password under $CURRENT_DIR, the database in the Docker
# volumes of compose project x64base_canvas_current.
#
#   fetch   clone the pinned release tag (shallow) and check the commit
#   build   configure, build the images, install gems + node modules + assets,
#           create and set up the database (long: about an hour the first time)
#   up      start postgres, redis, web, jobs; wait for the login page
#   seed    fake courses CNV101 + CNV103, a teacher, two students (idempotent)
#   token   seed, then write a 60-day token for the fake student to 0600 files
#           outside the repo (same folders as canvas_sandbox.sh token)
#   devkey  (C4) issue a developer key, public (default here: no secret, PKCE
#           only) or confidential, and write <slug>.client (+ .secret) where
#           CANVAS reads them; also resets the fake student's password into
#           $CURRENT_DIR/student1.pass. Then: CANVAS SITE ... ; CANVAS LOGIN
#   status  containers and the login page's HTTP code
#   stop    stop the containers, keep everything
#   down    remove the containers AND the database volumes (the clone stays)
set -euo pipefail

CURRENT_DIR="${X64BASE_CANVAS_CURRENT:-$HOME/.x64base/canvas-current}"
BIND="${X64BASE_CANVAS_CURRENT_BIND:-127.0.0.1:8792}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# The newest canvas-lms release tag when this was written (2026-12-13 PT),
# and the commit it points at. Move both together, never one alone.
REF="${X64BASE_CANVAS_REF:-release/2026-05-20.143}"
REF_COMMIT="${X64BASE_CANVAS_REF_COMMIT:-2e2b4a46d08e32667d4845f7b78e1214250345d3}"
REPO_URL="https://github.com/instructure/canvas-lms.git"
SRC="$CURRENT_DIR/canvas-lms"
PORT="${BIND##*:}"
SITE="http://localhost:$PORT"
SLUG="localhost-$PORT"
PASSFILE="$CURRENT_DIR/admin.pass"
PROJECT=x64base_canvas_current

TAG=canvas-current
# shellcheck source=canvas_sandbox_lib.sh
. "$HERE/canvas_sandbox_lib.sh"
require_loopback_bind "$BIND"

dc() {
  [ -d "$SRC" ] || die "no canvas-lms clone at $SRC. Run: $0 fetch"
  ( cd "$SRC" && X64BASE_CANVAS_ADMIN_PASS="$(cat "$PASSFILE" 2>/dev/null || true)" \
      COMPOSE_PROJECT_NAME="$PROJECT" \
      COMPOSE_FILE="docker-compose.yml:docker-compose.override.yml:docker-compose.x64base.yml" \
      docker compose "$@" )
}

running() { [ -n "$(dc ps -q --status running web 2>/dev/null)" ]; }
require_running() { running || die "the site is not running. Run: $0 up"; }
http_code() { curl -s -o /dev/null -m 60 -w '%{http_code}' "$SITE/login/canvas" 2>/dev/null || true; }

cmd_fetch() {
  command -v git >/dev/null || die "git not found"
  mkdir -p "$CURRENT_DIR"
  if [ ! -d "$SRC/.git" ]; then
    say "cloning canvas-lms $REF (shallow; about 1 GB)"
    git -c advice.detachedHead=false clone --quiet --depth 1 --branch "$REF" "$REPO_URL" "$SRC" ||
      die "clone failed. Under WSL on Grimwood run NET EGRESS OPEN first."
  fi
  local head
  head="$(git -C "$SRC" rev-parse HEAD)"
  [ "$head" = "$REF_COMMIT" ] ||
    die "$SRC is at $head, not the pinned $REF_COMMIT ($REF). Move it aside and fetch again."
  say "canvas-lms $REF at $head in $SRC"
}

write_config() {  # the only files written into the clone; all are gitignored there
  cp "$SRC"/docker-compose/config/*.yml "$SRC/config/"
  [ -f "$SRC/docker-compose.override.yml" ] ||
    cp "$SRC/config/docker-compose.override.yml.example" "$SRC/docker-compose.override.yml"
  cat > "$SRC/config/domain.yml" <<YML
development:
  domain: "localhost:$PORT"
test:
  domain: localhost
YML
  cat > "$SRC/docker-compose.x64base.yml" <<YML
# Written by x64base labtalk/canvas/sandbox/canvas_current.sh. Loopback only,
# fake data only. ENCRYPTION_KEY comes from canvas-lms's own dev example.
services:
  web:
    ports:
      - "$BIND:80"
    environment:
      ADDITIONAL_ALLOWED_HOSTS: "localhost,127.0.0.1"
      CANVAS_LMS_ADMIN_EMAIL: admin@example.invalid
      CANVAS_LMS_ADMIN_PASSWORD: \${X64BASE_CANVAS_ADMIN_PASS:-unset-run-canvas_current.sh-build}
      CANVAS_LMS_ACCOUNT_NAME: x64base Canvas current (fake data)
      CANVAS_LMS_STATS_COLLECTION: opt_out
  jobs:
    environment:
      ADDITIONAL_ALLOWED_HOSTS: "localhost,127.0.0.1"
YML
  [ -f "$SRC/.env" ] || : > "$SRC/.env"
}

database_ready() {
  dc exec -T postgres psql -U postgres -d canvas_development -tAc \
    "select 1 from pg_tables where tablename = 'users'" 2>/dev/null | grep -q 1
}

cmd_build() {
  need_docker; cmd_fetch
  make_admin_pass "$PASSFILE"
  write_config
  local log="$CURRENT_DIR/build.log"
  say "building the images (log: $log)"
  # USER_ID lets the container write the mounted clone as you; root (uid 0)
  # cannot be remapped, so it is passed only for an ordinary user.
  local uid_arg=()
  [ "$(id -u)" != 0 ] && uid_arg=(--build-arg "USER_ID=$(id -u)")
  dc build --pull "${uid_arg[@]}" postgres web jobs > "$log" 2>&1 ||
    die "image build failed; see $log (a refused host means NET EGRESS is closed)"
  say "installing gems, node modules and assets (the long step; log: $log)"
  dc run --rm web ./script/install_assets.sh >> "$log" 2>&1 || die "install_assets failed; see $log"
  dc up -d postgres redis >> "$log" 2>&1
  if database_ready; then
    say "database already set up"
  else
    say "creating and setting up the database"
    dc run --rm web bundle exec rake db:create db:initial_setup >> "$log" 2>&1 ||
      die "db:initial_setup failed; see $log"
  fi
  say "BUILT. Next: $0 up"
}

cmd_up() {
  need_docker
  [ -f "$SRC/docker-compose.x64base.yml" ] || die "not built yet. Run: $0 build"
  dc up -d postgres redis web jobs
  say "waiting for $SITE (development mode compiles on the first request; up to 15 minutes)"
  local i
  for i in $(seq 1 90); do [ "$(http_code)" = 200 ] && break; sleep 10; done
  [ "$(http_code)" = 200 ] || die "web did not answer 200 at $SITE/login/canvas (logs: cd $SRC && docker compose logs web)"
  say "UP: $SITE (canvas-lms $REF, fake data only)"
}

rails_runner() {  # extra -e NAME=VALUE first; the script path last
  dc exec -T "${@:1:$#-1}" web bash -c "cd /usr/src/app && bundle exec rails runner ${!#}" 2>/dev/null
}

copy_seed() { dc cp "$HERE/seed_canvas_sandbox.rb" web:/tmp/seed_canvas_sandbox.rb >/dev/null; }

cmd_seed() {
  need_docker; require_running; copy_seed
  rails_runner /tmp/seed_canvas_sandbox.rb | grep '^SEED:' || die "seed failed"
}

cmd_token() {
  need_docker; require_running; copy_seed
  store_seed_token "$(rails_runner -e SEED_PRINT_TOKEN=1 /tmp/seed_canvas_sandbox.rb)" "$SLUG" "$SITE"
}

cmd_devkey() {
  need_docker; require_running
  dc cp "$HERE/devkey_canvas_sandbox.rb" web:/tmp/devkey_canvas_sandbox.rb >/dev/null
  store_devkey "$(rails_runner -e DEVKEY_KIND="${1:-public}" /tmp/devkey_canvas_sandbox.rb)" "$SLUG" "$SITE" "$CURRENT_DIR"
}

cmd_status() {
  need_docker
  say "source: $SRC ($REF)"
  dc ps --format '{{.Service}} {{.State}} {{.Status}}' 2>/dev/null || true
  if running; then say "web: HTTP $(http_code) at $SITE/login/canvas"
  else say "containers not running -- run: $0 up"; fi
}

case "${1:-}" in
  fetch)  cmd_fetch ;;
  build)  cmd_build ;;
  up)     cmd_up ;;
  seed)   cmd_seed ;;
  token)  cmd_token ;;
  devkey) cmd_devkey "${2:-public}" ;;
  status) cmd_status ;;
  stop)   need_docker; dc stop ;;
  down)   need_docker; dc down -v ;;
  *) echo "usage: $0 fetch|build|up|seed|token|devkey|status|stop|down" >&2; exit 2 ;;
esac
