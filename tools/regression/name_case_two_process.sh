#!/usr/bin/env bash
# name_case_two_process.sh
# ============================================================================
# Linux-name-case lane, 2026-12-22. TWO PROGRAMS, TWO SPELLINGS, ONE LOCK.
#
# WHY THIS EXISTS. On a case-sensitive file system the engine now opens
# `udef` as UDEF.dbf (include/common/disk_case.hpp). The owner's condition on
# that fix: the real name is found ONCE, when the table opens, and every
# sidecar follows it -- because if one program locked UDEF.dbf.lock and
# another udef.dbf.lock, both would believe they had the table to themselves.
# This script is the measurement of that condition, with two LIVE engines.
#
# WHY A SHELL SCRIPT AND NOT A .dts. The property is CROSS-PROCESS; one engine
# instance cannot express it (same reason as lock_mutual_exclusion_regression.ps1).
#
# WHY POSIX ONLY. On Windows the file system already folds case, so the
# question cannot arise; the script exits 0 with SKIP there.
#
# WHAT IT DOES
#   T1  program A opens CASELOCK by its real name and takes LOCK TABLE, and
#       stays running; program B opens `caselock` and asks LOCK TABLE. B must be
#       REFUSED, and exactly one .lock sidecar may exist.
#   T2  the mirror: A opens `caselock`, B opens `CASELOCK`. Same verdict.
#   T3  a control: after A exits, B's LOCK TABLE under the other spelling
#       succeeds -- so T1/T2 red only because A held the lock, not because
#       lower case cannot lock at all.
#   T4  twins: with CASETWIN.dbf and casetwin.dbf both on disk (made with cp,
#       because the engine itself will not make a twin), `USE CaseTwin` opens
#       nothing and its refusal names both files; `USE casetwin` opens the
#       exact one.
#   T5  ERASE prints the real file name it deletes (owner condition 2).
#
# Usage:  tools/regression/name_case_two_process.sh <path-to-dottalkpp-exe>
#   The exe's ../data is the data root, as for every runtime.
# Exit codes: 0 all pass (or SKIP), 1 one or more failures, 2 setup failed.
#
# Residue: CASELOCK and CASETWIN in dbf/sandbox are erased at the end; the
# script makes nothing else.
# ============================================================================
set -u

case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*|Windows_NT) echo "SKIP: Windows folds case already"; exit 0 ;;
esac

EXE="${1:?usage: $0 <dottalkpp exe>}"
EXE="$(cd "$(dirname "$EXE")" && pwd)/$(basename "$EXE")"
DATA="$(cd "$(dirname "$EXE")/../data" && pwd)" || { echo "SETUP: no data root"; exit 2; }
SB="$DATA/dbf/sandbox"
WORK="$(mktemp -d)"
PASS=0; FAIL=0
trap 'rm -rf "$WORK"' EXIT

ok()   { echo "  PASS  $1"; PASS=$((PASS+1)); }
bad()  { echo "  FAIL  $1"; [ -n "${2:-}" ] && sed 's/^/        | /' "$2"; FAIL=$((FAIL+1)); }

run() {   # run <outfile> <line>...   one engine, one script, waits for it
  local out="$1"; shift
  printf '%s\n' "SET PATH DBF dbf/sandbox" "$@" "QUIT" > "$WORK/s.dts"
  ( cd "$DATA" && "$EXE" --script "$WORK/s.dts" ) > "$out" 2>&1
}

hold_start() {  # hold_start <spelling>   program A: open, LOCK TABLE, stay alive
  rm -f "$WORK/a.in"; mkfifo "$WORK/a.in"
  ( cd "$DATA" && "$EXE" < "$WORK/a.in" ) > "$WORK/a.out" 2>&1 &
  APID=$!
  exec 7> "$WORK/a.in"
  printf '%s\n' "SET PATH DBF dbf/sandbox" "USE $1" "LOCK TABLE" "? \"A_LOCKED\"" >&7
  for _ in $(seq 1 100); do grep -q A_LOCKED "$WORK/a.out" 2>/dev/null && return 0; sleep 0.1; done
  return 1
}
hold_stop() { printf 'QUIT\n' >&7; exec 7>&-; wait "$APID" 2>/dev/null; }

locks() { ls "$SB" | grep -ic '^caselock\.dbf\.lock$'; }

# --- setup ------------------------------------------------------------------
run "$WORK/setup.out" "ERASE CASELOCK CONFIRM" "ERASE CASETWIN CONFIRM" \
    "CREATE X64 CASELOCK (ID N(4), MARK C(10))" "APPEND" "REPLACE ID WITH 1" \
    "REPLACE MARK WITH \"LOCK\"" "CLOSE"
[ -f "$SB/CASELOCK.dbf" ] || { echo "SETUP FAILED: CASELOCK.dbf not made"; cat "$WORK/setup.out"; exit 2; }
rm -f "$SB"/CASELOCK.dbf.lock*

echo "name-case two-process regression ($EXE)"

for pair in "CASELOCK caselock" "caselock CASELOCK"; do
  set -- $pair
  label="A opens $1, B opens $2"
  if ! hold_start "$1"; then bad "$label: program A never took the lock" "$WORK/a.out"; hold_stop; continue; fi
  run "$WORK/b.out" "USE $2" "LOCK TABLE" "LOCK STATUS"
  n=$(locks)
  if grep -qiE "failed|locked by|held by|refus|cannot lock|not acquired|busy" "$WORK/b.out" && [ "$n" = 1 ]; then
    ok "$label: B refused, one sidecar ($(ls "$SB" | grep -i '^caselock\.dbf\.lock$'))"
  else
    bad "$label: B was not refused or sidecars=$n" "$WORK/b.out"
  fi
  hold_stop
  rm -f "$SB"/CASELOCK.dbf.lock*
done

# T3 control: nobody holds it, the other spelling locks fine
run "$WORK/c.out" "USE caselock" "LOCK TABLE" "LOCK STATUS"
if grep -qiE "failed|locked by|held by|refus|cannot lock|not acquired|busy" "$WORK/c.out"; then
  bad "control: an unheld table refused LOCK TABLE" "$WORK/c.out"
else ok "control: unheld table locks under the other spelling"; fi
rm -f "$SB"/CASELOCK.dbf.lock*

# T4 twins
cp "$SB/CASELOCK.dbf" "$SB/CASETWIN.dbf"; cp "$SB/CASELOCK.dbf" "$SB/casetwin.dbf"
run "$WORK/t.out" "USE CaseTwin"
if grep -q "CASETWIN.dbf" "$WORK/t.out" && grep -q "casetwin.dbf" "$WORK/t.out" && ! grep -qi "^Opened" "$WORK/t.out"; then
  ok "twins: ambiguous name opened nothing and named both"
else bad "twins: ambiguous name" "$WORK/t.out"; fi
run "$WORK/t2.out" "USE casetwin" "? \"T4_EXACT:\" + DBF()"
if grep -qi "opened" "$WORK/t2.out" && grep -q "casetwin" "$WORK/t2.out"; then
  ok "twins: exact spelling opens the exact file"
else bad "twins: exact spelling" "$WORK/t2.out"; fi
rm -f "$SB/casetwin.dbf"

# T5 ERASE names the real files (lower-case request, upper-case files)
run "$WORK/e.out" "ERASE casetwin CONFIRM" "ERASE caselock CONFIRM"
if grep -q "CASETWIN.dbf" "$WORK/e.out" && grep -q "CASELOCK.dbf" "$WORK/e.out" \
   && [ ! -e "$SB/CASETWIN.dbf" ] && [ ! -e "$SB/CASELOCK.dbf" ]; then
  ok "ERASE deleted and named the real files"
else bad "ERASE real names" "$WORK/e.out"; fi

echo "passed $PASS, failed $FAIL"
[ "$FAIL" = 0 ]
