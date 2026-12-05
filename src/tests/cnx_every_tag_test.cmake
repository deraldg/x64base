# @dottalk.file v1
# subsystem: index
# layer: test
# owns: a CNX index keeps every tag current on a record write, not only the active order
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: experimental
#
# AIF-177 WM-8a, scoping doc s7.0 item 2 (owner ruling OW7 "gold", 2026-12-04).
# A record write captured and maintained only the ACTIVE CNX tag. Every other
# tag in the container was left wrong:
#   - a direct REPLACE of a field indexed by a tag that is not the order;
#   - a buffered COMMIT with SET INDEXTXN ON, which then skipped the rebuild
#     because the index reported itself maintained.
# Measured before the fix in labtalk/proofs/runs/20261204_aif177_ow7_index/
# (run3, run4: .F.) and after in labtalk/proofs/runs/20261205_aif177_wm8a/.
# Each table carries two tags; each edit changes the tag that is NOT the order,
# and the check then orders by that tag. The reopen checks read the container
# the commit saved, so the fix is proven on disk and not only in memory.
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

set(_checks direct_lname_top_AAAAA buffered_sid_top_1 buffered_sid_second_5
            buffered_append_lname_bottom_ZZZZZ reopen_sid_top_1 reopen_lname_top_AAAAA)

set(_script "SET ECHO OFF\nSTOP_ON_ERROR OFF\nCLOSE ALL\n")
foreach(_case "X64;CET_X" "VFP;CET_V")
  list(GET _case 0 _fmt)
  list(GET _case 1 _t)
  string(APPEND _script
    "SELECT 0\n"
    "CREATE ${_fmt} ${_t} (SID N(8,0), LNAME C(20))\n"
    "APPEND\nREPLACE SID WITH 40\nREPLACE LNAME WITH \"MILLER\"\n"
    "APPEND\nREPLACE SID WITH 10\nREPLACE LNAME WITH \"ANDERSON\"\n"
    "APPEND\nREPLACE SID WITH 30\nREPLACE LNAME WITH \"ZEBRA\"\n"
    "APPEND\nREPLACE SID WITH 20\nREPLACE LNAME WITH \"YOUNG\"\n"
    "CNX CREATE\nCNX ADDTAG LNAME\nCNX ADDTAG SID\nREBUILD\n"
    "SET ORDER TAG SID\n"
    "GO 1\nREPLACE LNAME WITH \"AAAAA\"\n"
    "SET ORDER TAG LNAME\nGO TOP\n"
    "? \"${_t}_direct_lname_top_AAAAA:\" + (ALLTRIM(LNAME) = \"AAAAA\")\n"
    "SET INDEXTXN ON\nTABLE BUFFER ON\n"
    "GO 3\nREPLACE SID WITH 5\n"
    "APPEND BLANK\nREPLACE SID WITH 1\nREPLACE LNAME WITH \"ZZZZZ\"\n"
    "COMMIT\nTABLE BUFFER OFF\nSET INDEXTXN OFF\n"
    "SET ORDER TAG SID\nGO TOP\n"
    "? \"${_t}_buffered_sid_top_1:\" + (SID = 1)\n"
    "SKIP\n"
    "? \"${_t}_buffered_sid_second_5:\" + (SID = 5)\n"
    "SET ORDER TAG LNAME\nGO BOTTOM\n"
    "? \"${_t}_buffered_append_lname_bottom_ZZZZZ:\" + (ALLTRIM(LNAME) = \"ZZZZZ\")\n"
    "CLOSE\n"
    "USE ${_t}\nSET INDEX TO ${_t}.cnx\n"
    "SET ORDER TAG SID\nGO TOP\n"
    "? \"${_t}_reopen_sid_top_1:\" + (SID = 1)\n"
    "SET ORDER TAG LNAME\nGO TOP\n"
    "? \"${_t}_reopen_lname_top_AAAAA:\" + (ALLTRIM(LNAME) = \"AAAAA\")\n"
    "CLOSE\n")
endforeach()
string(APPEND _script "QUIT\n")
file(WRITE "${WORK}/data/scripts/cnx_every_tag.dts" "${_script}")

execute_process(
  COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/cnx_every_tag.dts"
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
  message(FATAL_ERROR "CNX_EVERY_TAG: the CLI did not take the throwaway data root ${WORK}/data; see ${WORK}/stdout.txt")
endif()

set(_n 0)
foreach(_t CET_X CET_V)
  foreach(_m IN LISTS _checks)
    math(EXPR _n "${_n} + 1")
    string(FIND "${_out}" "${_t}_${_m}:.T." _pos)
    if(_pos LESS 0)
      message(FATAL_ERROR "CNX_EVERY_TAG: FAIL at ${_t}_${_m}; see ${WORK}/stdout.txt")
    endif()
  endforeach()
endforeach()

foreach(_bad "index update failed" "did not clear stale state")
  string(FIND "${_out}" "${_bad}" _pos)
  if(NOT _pos LESS 0)
    message(FATAL_ERROR "CNX_EVERY_TAG: a write reported '${_bad}'; see ${WORK}/stdout.txt")
  endif()
endforeach()

message(STATUS "CNX_EVERY_TAG: PASS -- ${_n} of ${_n} order checks")
