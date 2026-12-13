# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: CONCH client answers cleanly with no daemon, finds the token file, never prints the token
# project: project.bbs.cooperation
# lane: AIF-195
# owner: member.derald
# status: experimental
#
# AIF-195 slice C2. CONCH is a socket client of the BBS daemon; the daemon's
# lease logic is covered by the conch_lease_smoke ctest (fake clock). This test
# needs NO daemon and proves the client side:
#   - CONCH USAGE prints its usage;
#   - CONCH WHO finds the member's token file under X64BASE_BBS_STATE/tokens
#     and never prints the token itself;
#   - with nothing listening (DOTTALK_BBS_PORT=9) STATUS and TAKE say the
#     daemon is not reachable and the script carries on;
#   - a member with no token file gets the "USER TOKEN" hint for TAKE, and its
#     STATUS falls back to the read-only table view (no tables here: says so);
#   - the owner is never told to run USER TOKEN on itself (it would replace the
#     owner's password); without a login or console the hint says USER LOGIN;
#   - RELEASE with no lease taken in this session asks for the number;
#   - an unknown verb is refused by name.
#
# Usage: cmake -DDOTTALKPP=<exe> -DWORK=<scratch dir> -P <this file>

if(NOT DOTTALKPP OR NOT WORK)
  message(FATAL_ERROR "need -DDOTTALKPP=<exe> -DWORK=<dir>")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/bin" "${WORK}/state/tokens")
foreach(_d dbf indexes lmdb workspaces schemas projects scripts tests help logs sys tmp)
  file(MAKE_DIRECTORY "${WORK}/data/${_d}")
endforeach()
get_filename_component(_exe_dir "${DOTTALKPP}" DIRECTORY)
get_filename_component(_exe_name "${DOTTALKPP}" NAME)
file(GLOB _libs "${_exe_dir}/*.dll" "${_exe_dir}/*.so" "${_exe_dir}/*.so.*" "${_exe_dir}/*.dylib")
file(COPY "${DOTTALKPP}" ${_libs} DESTINATION "${WORK}/bin")

set(_secret "conchtest0secret0token0value")
file(WRITE "${WORK}/state/tokens/member.ai.claude.cowork.token" "${_secret}")

string(CONCAT _script
  "SET ECHO OFF\n"
  "STOP_ON_ERROR OFF\n"
  "? \"CONCHT_begin\"\n"
  "CONCH USAGE\n"
  "CONCH MEMBER member.ai.claude.cowork\n"
  "CONCH WHO\n"
  "CONCH STATUS\n"
  "CONCH TAKE git:ccode TTL 60 :: ctest\n"
  "CONCH LOG git:ccode LAST 5\n"
  "? \"CONCHT_after_take\"\n"
  "CONCH RELEASE git:ccode\n"
  "CONCH BOGUS\n"
  "CONCH MEMBER member.nobody\n"
  "CONCH TAKE git:ccode\n"
  "CONCH STATUS\n"
  "CONCH MEMBER member.derald\n"
  "CONCH TAKE git:ccode\n"
  "? \"CONCHT_end\"\n"
  "QUIT\n")
file(WRITE "${WORK}/data/scripts/conch_cli.dts" "${_script}")
file(WRITE "${WORK}/empty_stdin.txt" "")

# Port 9 (discard) is closed on every supported host; nothing answers there.
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env DOTTALK_BBS_PORT=9 "X64BASE_BBS_STATE=${WORK}/state"
          --unset=X64BASE_CONCH_MEMBER --unset=X64BASE_CONCH_TOKEN
          "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/conch_cli.dts"
  WORKING_DIRECTORY "${WORK}/data"
  INPUT_FILE "${WORK}/empty_stdin.txt"
  RESULT_VARIABLE _rc
  OUTPUT_VARIABLE _out
  ERROR_VARIABLE _err
  TIMEOUT 120)
file(WRITE "${WORK}/stdout.txt" "${_out}")
file(WRITE "${WORK}/stderr.txt" "${_err}")

set(_n 0)
foreach(_want
    "CONCHT_begin"
    "CONCH TAKE <key> [TTL <s>]"
    "CONCH: member is member.ai.claude.cowork"
    "CONCH token  : found in"
    "CONCH daemon : 127.0.0.1:9"
    "the BBS daemon is not reachable on 127.0.0.1:9"
    "CONCHT_after_take"
    "CONCH LOG [<key>] [LAST <n>]"
    "no lease for git:ccode was taken in this session"
    "CONCH: unknown verb BOGUS"
    "no token for member.nobody"
    "USER TOKEN member.nobody"
    "read from the tables: no daemon credential for member.nobody"
    "no conch tables in"
    "Do not run USER TOKEN on the owner"
    "CONCHT_end")
  math(EXPR _n "${_n} + 1")
  string(FIND "${_out}" "${_want}" _pos)
  if(_pos LESS 0)
    message(FATAL_ERROR "CONCH_CLI: FAIL, missing '${_want}'; see ${WORK}/stdout.txt")
  endif()
endforeach()

foreach(_bad "Unknown command: CONCH" "${_secret}" "the owner writes one with USER TOKEN member.derald")
  string(FIND "${_out}" "${_bad}" _pos)
  if(NOT _pos LESS 0)
    message(FATAL_ERROR "CONCH_CLI: FAIL, found a forbidden string; see ${WORK}/stdout.txt")
  endif()
endforeach()

message(STATUS "CONCH_CLI: PASS -- ${_n} of ${_n} checks")
