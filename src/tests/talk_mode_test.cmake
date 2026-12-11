# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: TALK fails cleanly with no model server, refuses cloud models, and leaves SET TALK alone
# project: project.x64base.local_ai
# lane: AIF-192
# owner: member.derald
# status: experimental
#
# AIF-192 (owner "go" 2026-12-10). TALK is the house AI talk mode. AI is
# optional, so this test needs NO model server and must pass on a machine that
# has none: DOTTALK_TALK_PORT points TALK at a loopback port where nothing
# listens, and the test proves
#   - TALK <text> ends in one clean line and the script carries on. The test
#     root has no identity catalog, so the CLI runs as the boot identity
#     member.public, which lacks chat.invoke: the line is the permission
#     refusal. With chat.invoke it would be the "no local model server" line;
#     either is accepted, nothing else is;
#   - TALK alone enters talk mode, and in a script the lines after it are read
#     by talk mode (as BROWSE does) until EXIT, then the script resumes;
#   - TALK MODEL <name>:cloud is refused (local-only rule, AIF-187 O-a);
#   - TALK USAGE prints its usage;
#   - SET TALK ON|OFF still answers with its own xBase status line.
#
# Usage: cmake -DDOTTALKPP=<exe> -DWORK=<scratch dir> -P <this file>
# The exe is copied into WORK/bin so the CLI's data-root search finds WORK/data
# and never the developer's runtime store.

if(NOT DOTTALKPP OR NOT WORK)
  message(FATAL_ERROR "need -DDOTTALKPP=<exe> -DWORK=<dir>")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/bin")
foreach(_d dbf indexes lmdb workspaces schemas projects scripts tests help logs sys tmp)
  file(MAKE_DIRECTORY "${WORK}/data/${_d}")
endforeach()
get_filename_component(_exe_dir "${DOTTALKPP}" DIRECTORY)
get_filename_component(_exe_name "${DOTTALKPP}" NAME)
file(GLOB _libs "${_exe_dir}/*.dll" "${_exe_dir}/*.so" "${_exe_dir}/*.so.*" "${_exe_dir}/*.dylib")
file(COPY "${DOTTALKPP}" ${_libs} DESTINATION "${WORK}/bin")

# string(CONCAT), not set(): set() with several arguments makes a ;-list, and the
# semicolons would land in the script (first run on Grimwood: "Unknown command: ;TALK").
string(CONCAT _script
  "SET ECHO OFF\n"
  "STOP_ON_ERROR OFF\n"
  "? \"TALKT_begin\"\n"
  "TALK USAGE\n"
  "TALK what does SET DELETED ON do\n"
  "? \"TALKT_after_oneshot\"\n"
  "TALK MODEL qwen3:480b-cloud\n"
  "TALK STATUS\n"
  "TALK\n"
  "CLEAR\n"
  "hello from the talk mode test\n"
  "EXIT\n"
  "? \"TALKT_after_mode\"\n"
  "SET TALK OFF\n"
  "SET TALK ON\n"
  "? \"TALKT_end\"\n"
  "QUIT\n")
file(WRITE "${WORK}/data/scripts/talk_mode.dts" "${_script}")
file(WRITE "${WORK}/empty_stdin.txt" "")

# Port 9 (discard) is closed on every supported host; nothing answers there.
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env DOTTALK_TALK_PORT=9 DOTTALK_TALK_MODEL=qwen3:8b
          "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/talk_mode.dts"
  WORKING_DIRECTORY "${WORK}/data"
  INPUT_FILE "${WORK}/empty_stdin.txt"
  RESULT_VARIABLE _rc
  OUTPUT_VARIABLE _out
  ERROR_VARIABLE _err
  TIMEOUT 120)
file(WRITE "${WORK}/stdout.txt" "${_out}")
file(WRITE "${WORK}/stderr.txt" "${_err}")

# A question ends in exactly one of these two clean lines (see the header).
string(FIND "${_out}" "chat.invoke denied" _deny)
string(FIND "${_out}" "no local model server answers on 127.0.0.1:9" _noserver)
if(_deny LESS 0 AND _noserver LESS 0)
  message(FATAL_ERROR "TALK_MODE: FAIL, a question ended in neither the chat.invoke refusal nor the no-server line; see ${WORK}/stdout.txt")
endif()

set(_n 1)
foreach(_want
    "TALKT_begin"
    "TALK MODEL <name>"
    "TALKT_after_oneshot"
    "is a cloud model; TALK is local only"
    "Server      : not running"
    "Entered TALK mode"
    "TALK: conversation cleared."
    "Leaving TALK."
    "TALKT_after_mode"
    "Talk is OFF"
    "Talk is ON"
    "TALKT_end")
  math(EXPR _n "${_n} + 1")
  string(FIND "${_out}" "${_want}" _pos)
  if(_pos LESS 0)
    message(FATAL_ERROR "TALK_MODE: FAIL, missing '${_want}'; see ${WORK}/stdout.txt")
  endif()
endforeach()

foreach(_bad "Unknown command: TALK" "model is now qwen3:480b-cloud")
  string(FIND "${_out}" "${_bad}" _pos)
  if(NOT _pos LESS 0)
    message(FATAL_ERROR "TALK_MODE: FAIL, found '${_bad}'; see ${WORK}/stdout.txt")
  endif()
endforeach()

message(STATUS "TALK_MODE: PASS -- ${_n} of ${_n} checks")
