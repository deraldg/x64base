#!/usr/bin/env bash
# @dottalk.file v1
# subsystem: labtalk.lti
# layer: helper
# owns: local Moodle test LMS for the LTI 1.3 tool lane (slice L0) and the MOODLE command sandbox (ruling M-k)
# project: project.labtalk.lms
# lane: AIF-194
# owner: member.derald
# status: candidate
# entry: bash labtalk/lti/sandbox/moodle_sandbox.sh up|seed|house-seed|house-course|ws-token|lti-register|lti-add-activity|lti-grades|status|stop|down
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
#   house-seed [instance] [--check]   AIF-200 S4: load the LabTalk house schema (fictional
#           college, default instance mcc) from the CSVs that
#           `labtalk/house_schema/scripts/house_bundle.py moodle` writes: category tree,
#           one course per class section, students + teachers + enrolments, through
#           Moodle's own tool_uploadcourse / tool_uploaduser (idempotent). LTI101 untouched.
#   ws-token  read-only web service x64base_readonly for lti_student1, one fake
#           graded assignment, and a token written ONLY to 0600 files outside
#           the repo: $SANDBOX_DIR/ws_readonly.token, ~/.local/share/x64base/
#           moodle/<host>-<port>.token and, under WSL, the Windows user's
#           %LOCALAPPDATA%\x64base\moodle\<host>-<port>.token (LabTalk campus)
#   lti-register <tool_base_url> <public_key.pem>
#   lti-add-activity <returndata.json> [course]   (L2 test harness: save a deep-linked activity;
#           course shortname defaults to LTI101)
#   house-course <shortname>             (AIF-200 S5 test harness: a house course's Moodle ids)
#   lti-grades <cmid>                    (L3 test harness: read that activity's gradebook column)
#           register the x64base LTI 1.3 tool + an LTI101 activity (AIF-194 L1)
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
OWNERPASS="$SANDBOX_DIR/owner.pass"   # AIF-194 L4: owner's own sandbox teacher account lti_owner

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

IMAGES="moodlehq/moodle-php-apache:8.3 postgres:17 axllent/mailpit:v1.10"

# First run needs the network (two clones + image pulls). Probe it in seconds
# instead of letting git hang for two minutes. On Grimwood the WSL VM's
# outbound traffic is blocked by design (AIF-053 egress isolation).
need_net() {
  local missing=0 i
  [ -d "$MD/.git" ] && [ -d "$WWW/.git" ] || missing=1
  for i in $IMAGES; do docker image inspect "$i" >/dev/null 2>&1 || missing=1; done
  [ "$missing" = 1 ] || return 0
  timeout 10 git ls-remote -q https://github.com/moodlehq/moodle-docker HEAD >/dev/null 2>&1 && return 0
  die "first run must download, but github.com is unreachable from here (10 s probe).
  On Grimwood this is WSL egress isolation (AIF-053), not a fault. As owner, in DotTalk++:
    USER LOGIN member.derald
    NET EGRESS OPEN MINUTES 20 moodle sandbox first download
  run '$0 up' again, then close it:  NET EGRESS CLOSE
  After the first up everything is cached and no egress is needed."
}

running() { [ -n "$(dc ps --status running -q webserver 2>/dev/null)" ]; }

require_running() {
  running && return 0
  if [ -d "$MD/.git" ] && dc ps -a -q webserver 2>/dev/null | grep -q .; then
    die "containers exist but are not running (stopped, or WSL shut down after its last window closed). Run: $0 up"
  fi
  die "sandbox not set up yet. Run: $0 up"
}

fetch_sources() {
  mkdir -p "$SANDBOX_DIR"
  need_net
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
  require_running
  installed || die "site not installed; run: $0 up"
  dc cp "$HERE/seed_lti_sandbox.php" webserver:/tmp/seed_lti_sandbox.php
  mkdir -p "$SANDBOX_DIR"
  ( umask 077
    [ -s "$OWNERPASS" ] || { head -c 15 /dev/urandom | od -An -tx1 | tr -d ' \n'; echo 'Aa#1'; } > "$OWNERPASS" )
  chmod 600 "$OWNERPASS" 2>/dev/null || true
  dc cp "$OWNERPASS" webserver:/tmp/x64base_owner.pass
  php_in /tmp/seed_lti_sandbox.php --owner-pass-file /tmp/x64base_owner.pass
  dc exec -T webserver rm -f /tmp/x64base_owner.pass
  say "owner teacher account lti_owner: password in $OWNERPASS (never committed)"
}

write_token_file() {  # $1 = target path; token on stdin; never echoed
  mkdir -p "$(dirname "$1")"
  ( umask 077; cat > "$1" )
  chmod 600 "$1" 2>/dev/null || true
  say "token written to $1"
}

cmd_house_seed() {  # [instance] [--check]  (AIF-200 S4)
  need
  local inst="mcc" check=0 a
  for a in "$@"; do
    case "$a" in
      --check) check=1 ;;
      -*) die "usage: $0 house-seed [instance] [--check]" ;;
      *) inst="$a" ;;
    esac
  done
  case "$inst" in *[!a-z0-9_]*|"") die "instance must be lowercase letters, digits or _: $inst" ;; esac
  local root src ct
  root="$(cd "$HERE/../../.." && pwd)"
  src="$root/dottalkpp/data/systems/labtalk_house/moodle/$inst"
  [ -f "$src/expect.json" ] || die "no $src/expect.json; run: python3 labtalk/house_schema/scripts/house_bundle.py moodle --instance $inst"
  require_running
  installed || die "site not installed; run: $0 up"
  ct="/tmp/house_$inst"
  dc exec -T webserver rm -rf "$ct"
  dc cp "$src" "webserver:$ct"
  dc cp "$HERE/seed_house_sandbox.php" webserver:/tmp/seed_house_sandbox.php
  if [ "$check" -eq 0 ]; then
    php_in /tmp/seed_house_sandbox.php --prep "$ct"
    say "courses (tool_uploadcourse, createorupdate)"
    php_in public/admin/tool/uploadcourse/cli/uploadcourse.php --mode=createorupdate \
      --updatemode=dataonly --file="$ct/courses.csv" --delimiter=comma | tail -n 8
    say "users + enrolments (tool_uploaduser, add new and update existing)"
    php_in public/admin/tool/uploaduser/cli/uploaduser.php --file="$ct/users_pw.csv" \
      --uutype=2 --uupasswordnew=0 --uuupdatetype=0 --uupasswordold=0 | tail -n 12
    dc exec -T webserver rm -f "$ct/users_pw.csv"
    say "one-time password file removed from the container"
  fi
  php_in /tmp/seed_house_sandbox.php --check "$ct"
}

cmd_ws_token() {
  need
  require_running
  installed || die "site not installed; run: $0 up"
  dc cp "$HERE/ws_readonly_sandbox.php" webserver:/tmp/ws_readonly_sandbox.php
  local out tok slug
  out="$(php_in /tmp/ws_readonly_sandbox.php --emit-token)"
  printf '%s\n' "$out" | grep -v '^WSTOKEN='
  tok="$(printf '%s\n' "$out" | sed -n 's/^WSTOKEN=//p' | head -1)"
  [ -n "$tok" ] || die "no token came back (see the ws: lines above)"
  slug="localhost-${WEB_PORT##*:}"
  printf '%s\n' "$tok" | write_token_file "$SANDBOX_DIR/ws_readonly.token"
  printf '%s\n' "$tok" | write_token_file "$HOME/.local/share/x64base/moodle/$slug.token"
  if command -v cmd.exe >/dev/null 2>&1 && command -v wslpath >/dev/null 2>&1; then
    local la
    la="$(cd /mnt/c 2>/dev/null; cmd.exe /c 'echo %LOCALAPPDATA%' 2>/dev/null | tr -d '\r')"
    if [ -n "$la" ] && [ "$la" != "%LOCALAPPDATA%" ]; then
      printf '%s\n' "$tok" | write_token_file "$(wslpath -u "$la")/x64base/moodle/$slug.token"
    fi
  fi
  say "read-only web service ready; probe it with: python src/labtalk/lms/moodle_probe.py"
}

cmd_lti_register() {  # $1 = tool base URL, $2 = tool public key PEM (AIF-194 L1)
  need
  [ $# -eq 2 ] || die "usage: $0 lti-register <tool_base_url> <public_key.pem>"
  [ -f "$2" ] || die "no such public key file: $2"
  require_running
  installed || die "site not installed; run: $0 up"
  dc cp "$HERE/register_lti_tool.php" webserver:/tmp/register_lti_tool.php
  dc cp "$2" webserver:/tmp/x64base_lti_tool_public.pem
  php_in /tmp/register_lti_tool.php "$1" /tmp/x64base_lti_tool_public.pem
}

cmd_lti_add_activity() {  # $1 = returndata JSON from contentitem_return, $2 = course (AIF-194 L2 test harness)
  need
  [ $# -eq 1 ] || [ $# -eq 2 ] || die "usage: $0 lti-add-activity <returndata.json> [course_shortname]"
  [ -f "$1" ] || die "no such file: $1"
  if [ $# -eq 2 ]; then case "$2" in *[!A-Za-z0-9_-]*|"") die "bad course shortname: $2" ;; esac; fi
  require_running
  dc cp "$HERE/add_deep_linked_activity.php" webserver:/tmp/add_deep_linked_activity.php
  dc cp "$1" webserver:/tmp/x64base_lti_returndata.json
  php_in /tmp/add_deep_linked_activity.php /tmp/x64base_lti_returndata.json ${2:+"$2"}
}

cmd_house_course() {  # $1 = house course shortname (AIF-200 S5 test harness)
  need
  [ $# -eq 1 ] || die "usage: $0 house-course <shortname>"
  case "$1" in *[!A-Za-z0-9_-]*|"") die "bad course shortname: $1" ;; esac
  require_running
  dc cp "$HERE/seed_house_sandbox.php" webserver:/tmp/seed_house_sandbox.php
  php_in /tmp/seed_house_sandbox.php --course "$1"
}

cmd_lti_grades() {  # $1 = cmid of an LTI activity (AIF-194 L3 test harness)
  need
  [ $# -eq 1 ] || die "usage: $0 lti-grades <cmid>"
  case "$1" in *[!0-9]*|"") die "cmid must be a number: $1" ;; esac
  require_running
  dc cp "$HERE/lti_activity_grades.php" webserver:/tmp/lti_activity_grades.php
  php_in /tmp/lti_activity_grades.php "$1"
}

cmd_status() {
  need
  [ -d "$MD/.git" ] || { say "not set up yet (no $MD). Run: $0 up"; return 0; }
  dc ps -a
  if ! running; then
    if dc ps -a -q webserver 2>/dev/null | grep -q .; then
      say "containers NOT RUNNING (stopped, or WSL shut down after its last window closed); the site is kept. Run: $0 up"
    else
      say "no containers (removed by down, or never started). Run: $0 up"
    fi
    return 0
  fi
  local code; code="$(curl -s -o /dev/null -w '%{http_code}' "http://localhost:${WEB_PORT##*:}/login/index.php" || true)"
  say "http login page: $code"
  if installed; then
    say "release: $(php_in admin/cli/cfg.php --name=release)"
    dc cp "$HERE/seed_lti_sandbox.php" webserver:/tmp/seed_lti_sandbox.php
    php_in /tmp/seed_lti_sandbox.php --check
    local hroot; hroot="$(cd "$HERE/../../.." && pwd)/dottalkpp/data/systems/labtalk_house/moodle/mcc"
    if [ -f "$hroot/expect.json" ]; then
      dc exec -T webserver rm -rf /tmp/house_mcc
      dc cp "$hroot" webserver:/tmp/house_mcc
      dc cp "$HERE/seed_house_sandbox.php" webserver:/tmp/seed_house_sandbox.php
      php_in /tmp/seed_house_sandbox.php --check /tmp/house_mcc || true
    fi
  else
    say "site not installed"
  fi
}

case "${1:-}" in
  up)     cmd_up ;;
  seed)   cmd_seed ;;
  house-seed) shift; cmd_house_seed "$@" ;;
  house-course) shift; cmd_house_course "$@" ;;
  ws-token) cmd_ws_token ;;
  lti-register) shift; cmd_lti_register "$@" ;;
  lti-add-activity) shift; cmd_lti_add_activity "$@" ;;
  lti-grades) shift; cmd_lti_grades "$@" ;;
  status) cmd_status ;;
  stop)   need; dc stop ;;
  down)   need; dc down ;;
  *) echo "usage: $0 up|seed|house-seed|house-course|ws-token|lti-register|lti-add-activity|lti-grades|status|stop|down" >&2; exit 2 ;;
esac
