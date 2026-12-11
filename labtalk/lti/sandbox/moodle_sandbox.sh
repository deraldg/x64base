#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: labtalk.lti
# layer: helper
# owns: local Moodle test LMS for the LTI 1.3 tool lane (slice L0) and the MOODLE command sandbox (ruling M-k)
# project: project.labtalk.lms
# lane: AIF-194
# owner: member.derald
# status: candidate
# entry: bash labtalk/lti/sandbox/moodle_sandbox.sh up|seed|status|stop|down
#
# Runs Moodle HQ's moodle-docker (GPL-3.0) with Postgres, bound to
# 127.0.0.1 only. All state (Moodle code, moodle-docker checkout, the
# generated admin password) lives OUTSIDE the repo, in $SANDBOX_DIR.
# Nothing here holds a credential, student record, or public endpoint.
#
#   up      clone pinned sources if missing, start db + webserver + mailpit
#           (Behat's selenium and exttests are NOT started: ~3.8 GB saved),
#           install site
#   seed    create course LTI101, teacher, two students (idempotent)
#   status  containers, HTTP code, Moodle release, seeded objects
#   stop    stop containers, keep them (site survives)
#   down    remove containers; the site database is GONE (re-run up)
set -euo pipefail

SANDBOX_DIR="${X64BASE_MOODLE_SANDBOX:-$HOME/.x64base/moodle-sandbox}"
MOODLE_BRANCH="${X64BASE_MOODLE_BRANCH:-MOODLE_503_STABLE}"
MOODLE_DOCKER_REF="${X64BASE_MOODLE_DOCKER_REF:-f0583ec8b00ebdefef51c99f15cd37e19299a998}"
WEB_PORT="${X64BASE_MOODLE_PORT:-127.0.0.1:8000}"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MD="$SANDBOX_DIR/moodle-docker"
WWW="$SANDBOX_DIR/moodle"
PASSFILE="$SANDBOX_DIR/admin.pass"

export MOODLE_DOCKER_WWWROOT="$WWW"
export MOODLE_DOCKER_DB=pgsql
export MOODLE_DOCKER_WEB_PORT="$WEB_PORT"
export COMPOSE_PROJECT_NAME=x64base_moodle

die() { echo "moodle-sandbox: STOP: $*" >&2; exit 1; }
say() { echo "moodle-sandbox: $*"; }
dc()  { "$MD/bin/moodle-docker-compose" "$@"; }
php_in() { dc exec -T webserver php "$@"; }

need() {
  command -v git >/dev/null || die "git not found"
  command -v docker >/dev/null || die "docker not found. In WSL install Docker Engine (or enable Docker Desktop WSL integration), then retry."
  docker info >/dev/null 2>&1 || die "docker is installed but the daemon is not reachable (is it running? is this user in the docker group?)"
}

fetch_sources() {
  mkdir -p "$SANDBOX_DIR"
  if [ ! -d "$MD/.git" ]; then
    say "cloning moodle-docker @ ${MOODLE_DOCKER_REF:0:9}"
    git clone -q https://github.com/moodlehq/moodle-docker "$MD"
  fi
  git -C "$MD" -c advice.detachedHead=false checkout -q "$MOODLE_DOCKER_REF"
  if [ ! -d "$WWW/.git" ]; then
    say "cloning Moodle $MOODLE_BRANCH (shallow)"
    git clone -q --depth 1 -b "$MOODLE_BRANCH" https://github.com/moodle/moodle.git "$WWW"
  fi
  [ -f "$WWW/config.php" ] || cp "$MD/config.docker-template.php" "$WWW/config.php"
}

installed() { php_in admin/cli/cfg.php --name=release >/dev/null 2>&1; }

cmd_up() {
  need; fetch_sources
  say "starting db, webserver, mailpit (web on http://$WEB_PORT; no selenium/exttests)"
  dc up -d webserver mailpit
  "$MD/bin/moodle-docker-wait-for-db"
  if installed; then
    say "site already installed"
  else
    umask 077
    [ -s "$PASSFILE" ] || { head -c 15 /dev/urandom | od -An -tx1 | tr -d ' \n'; echo 'Aa#1'; } > "$PASSFILE"
    say "installing site (admin password in $PASSFILE, never committed)"
    php_in admin/cli/install_database.php --agree-license \
      --fullname="x64base LTI sandbox" --shortname="x64lti" \
      --summary="Local Moodle for the x64base LTI 1.3 tool lane (AIF-194)" \
      --adminuser=admin --adminpass="$(cat "$PASSFILE")" --adminemail="admin@example.invalid" >/dev/null
  fi
  say "UP: $(php_in admin/cli/cfg.php --name=release)"
}

cmd_seed() {
  need
  installed || die "site not installed; run: $0 up"
  dc cp "$HERE/seed_lti_sandbox.php" webserver:/tmp/seed_lti_sandbox.php
  php_in /tmp/seed_lti_sandbox.php
}

cmd_status() {
  need
  dc ps
  local code; code="$(curl -s -o /dev/null -w '%{http_code}' "http://localhost:${WEB_PORT##*:}/login/index.php" || true)"
  say "http login page: $code"
  if installed; then
    say "release: $(php_in admin/cli/cfg.php --name=release)"
    dc cp "$HERE/seed_lti_sandbox.php" webserver:/tmp/seed_lti_sandbox.php
    php_in /tmp/seed_lti_sandbox.php --check
  else
    say "site not installed"
  fi
}

case "${1:-}" in
  up)     cmd_up ;;
  seed)   cmd_seed ;;
  status) cmd_status ;;
  stop)   need; dc stop ;;
  down)   need; dc down ;;
  *) echo "usage: $0 up|seed|status|stop|down" >&2; exit 2 ;;
esac
