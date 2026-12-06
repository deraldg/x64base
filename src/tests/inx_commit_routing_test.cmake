# @dottalk.file v1
# subsystem: index
# layer: test
# owns: buffered COMMIT re-sorts the attached INX order (VFP and dBASE)
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: experimental
#
# AIF-177 scoping doc s7.0 item 5 (2026-12-04). A buffered COMMIT on a table
# ordered by an INX must re-sort THAT INX. Two defects made it fail on VFP:
#   - bare REINDEX routed every non-0x03 table to CDX/BUILDLMDB, so a VFP table
#     never reached the INX rebuild ("INX/IDX reindex did not clear stale state");
#   - the INX rebuild guessed <table>.inx, so an index named apart from its
#     table was never found.
# Both tables here use an index named apart from the table, and both formats
# that may carry INX (owner model: dBASE uses INX; VFP uses INX or CNX).
# The edits put a different record first and last in sorted order than in
# record order, so a COMMIT that drops the order cannot pass by accident.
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

set(_script "SET ECHO OFF\nSTOP_ON_ERROR OFF\nCLOSE ALL\n")
foreach(_case "VFP;IRV;IRV_BYNAME" "DBASE;IRD;IRD_BYNAME")
  list(GET _case 0 _fmt)
  list(GET _case 1 _t)
  list(GET _case 2 _ix)
  string(APPEND _script
    "SELECT 0\n"
    "CREATE ${_fmt} ${_t} (SID N(8,0), LNAME C(20))\n"
    "APPEND\nREPLACE SID WITH 1\nREPLACE LNAME WITH \"MILLER\"\n"
    "APPEND\nREPLACE SID WITH 2\nREPLACE LNAME WITH \"ANDERSON\"\n"
    "APPEND\nREPLACE SID WITH 3\nREPLACE LNAME WITH \"ZEBRA\"\n"
    "APPEND\nREPLACE SID WITH 4\nREPLACE LNAME WITH \"YOUNG\"\n"
    "INDEX ON LNAME TAG ${_ix}\n"
    "SET INDEX TO ${_ix}.inx\n"
    "TABLE BUFFER ON\n"
    "GO 4\nREPLACE LNAME WITH \"AAAAA\"\n"
    "GO 3\nREPLACE LNAME WITH \"BBBBB\"\n"
    "COMMIT\n"
    "TABLE BUFFER OFF\n"
    "GO TOP\n"
    "? \"INXR_${_t}_top_AAAAA:\" + (ALLTRIM(LNAME) = \"AAAAA\")\n"
    "SKIP\n"
    "? \"INXR_${_t}_second_ANDERSON:\" + (ALLTRIM(LNAME) = \"ANDERSON\")\n"
    "SKIP\n"
    "? \"INXR_${_t}_third_BBBBB:\" + (ALLTRIM(LNAME) = \"BBBBB\")\n"
    "GO BOTTOM\n"
    "? \"INXR_${_t}_bottom_MILLER:\" + (ALLTRIM(LNAME) = \"MILLER\")\n"
    "CLOSE\n")
endforeach()
string(APPEND _script "QUIT\n")
file(WRITE "${WORK}/data/scripts/inx_commit_routing.dts" "${_script}")

execute_process(
  COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/inx_commit_routing.dts"
  WORKING_DIRECTORY "${WORK}/data"
  RESULT_VARIABLE _rc
  OUTPUT_VARIABLE _out
  ERROR_VARIABLE _err
  TIMEOUT 120)
file(WRITE "${WORK}/stdout.txt" "${_out}")
file(WRITE "${WORK}/stderr.txt" "${_err}")

string(FIND "${_out}" "${WORK}/data" _root_pos)
file(TO_NATIVE_PATH "${WORK}/data" _native_root)
string(FIND "${_out}" "${_native_root}" _native_pos)
if(_root_pos LESS 0 AND _native_pos LESS 0)
  message(FATAL_ERROR "INX_COMMIT_ROUTING: the CLI did not take the throwaway data root ${WORK}/data; see ${WORK}/stdout.txt")
endif()

set(_n 0)
foreach(_t IRV IRD)
  foreach(_m top_AAAAA second_ANDERSON third_BBBBB bottom_MILLER)
    math(EXPR _n "${_n} + 1")
    string(FIND "${_out}" "INXR_${_t}_${_m}:.T." _pos)
    if(_pos LESS 0)
      message(FATAL_ERROR "INX_COMMIT_ROUTING: FAIL at INXR_${_t}_${_m}; see ${WORK}/stdout.txt")
    endif()
  endforeach()
endforeach()

foreach(_bad "did not clear stale state" "BUILDLMDB")
  string(FIND "${_out}" "${_bad}" _pos)
  if(NOT _pos LESS 0)
    message(FATAL_ERROR "INX_COMMIT_ROUTING: COMMIT took the wrong reindex path ('${_bad}'); see ${WORK}/stdout.txt")
  endif()
endforeach()

message(STATUS "INX_COMMIT_ROUTING: PASS -- ${_n} of ${_n} order checks")
