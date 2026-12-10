# @dottalk.file v1
# subsystem: xindex
# layer: test
# owns: LMDB key format 3 -- equal keys in record order, and the refusals
# project: project.x64base.mainframe
# lane: AIF-186
# owner: member.derald
# status: experimental
#
# AIF-186, owner "yes" 2026-12-09. The record number at the end of every LMDB
# key is big-endian since KEY_FORMAT 3 (include/xindex/lmdb_key.hpp), so records
# with equal keys come back in record order. Before it, a 300-row table with one
# key value walked 256, 1, 257, 2, ... and ended on 255.
#
#   arm A  ties     : 300 rows keyed "B" and one keyed "A" walk 301, 1, 2, 3, 4
#                     and end on 300 (TOP, SKIPs, BOTTOM)
#   arm B  stamp    : the sidecar says KEY_FORMAT=3 and LMDB_HOST=<this machine>
#   arm C  format 2 : a sidecar rewritten to KEY_FORMAT=2 is refused with
#                     "run BUILDLMDB", and BUILDLMDB clears it
#   arm D  host     : a sidecar stamped by another kind of machine is refused
#   arm E  unbuild  : a tag LMDB cannot hold is removed and named; the rest stamp
#                     with "different kind of machine"
#
# Usage: cmake -DDOTTALKPP=<exe> -DWORK=<dir> -P lmdb_key_format_test.cmake

if(NOT DOTTALKPP OR NOT WORK)
  message(FATAL_ERROR "usage: -DDOTTALKPP=<exe> -DWORK=<dir>")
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

set(_fail 0)
function(run_cli name script out_var)
  file(WRITE "${WORK}/data/scripts/${name}.dts" "SET ECHO OFF\nSTOP_ON_ERROR OFF\n${script}QUIT\n")
  execute_process(
    COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/${name}.dts"
    WORKING_DIRECTORY "${WORK}/data"
    OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 300)
  file(WRITE "${WORK}/${name}.out.txt" "${_out}${_err}")
  set(${out_var} "${_out}${_err}" PARENT_SCOPE)
endfunction()

# The walk: "? 'R', RECNO()" lines print "R <n>"; collect the numbers.
function(recnos text out_var)
  string(REGEX MATCHALL "TIE=[0-9]+" _m "${text}")
  set(_l "")
  foreach(_x IN LISTS _m)
    string(REPLACE "TIE=" "" _x "${_x}")
    list(APPEND _l "${_x}")
  endforeach()
  set(${out_var} "${_l}" PARENT_SCOPE)
endfunction()

set(_walk "GO TOP\n? \"TIE=\" + LTRIM(STR(RECNO()))\n")
foreach(_i RANGE 1 4)
  string(APPEND _walk "SKIP\n? \"TIE=\" + LTRIM(STR(RECNO()))\n")
endforeach()
string(APPEND _walk "GO BOTTOM\n? \"TIE=\" + LTRIM(STR(RECNO()))\n")

# ---- arm A: build 300 equal keys and walk them --------------------------------
set(_s "CREATE X64 LK_TIES (K C(1))\nUSE LK_TIES\n")
foreach(_i RANGE 1 300)
  string(APPEND _s "APPEND BLANK\nREPLACE K WITH \"B\"\n")
endforeach()
string(APPEND _s "APPEND BLANK\nREPLACE K WITH \"A\"\n")
string(APPEND _s "INDEX ON K TAG K\n${_walk}CLOSE\n")
run_cli(armA "${_s}" _outA)
recnos("${_outA}" _gotA)
# Record 301 first proves INDEX order (physical order starts at 1); 1, 2, 3
# after it prove ties in record order. Format 2 walked 301, 256, 1, 257, 2 and
# ended on 255.
set(_wantA "301;1;2;3;4;300")
if(NOT _gotA STREQUAL _wantA)
  message(SEND_ERROR "arm A (ties): walked [${_gotA}], want [${_wantA}]; see ${WORK}/armA.out.txt")
  set(_fail 1)
endif()

# ---- arm B: the stamp ---------------------------------------------------------
set(_meta "${WORK}/data/indexes/LK_TIES.cdx.meta")
if(NOT EXISTS "${_meta}")
  message(FATAL_ERROR "arm B: no sidecar at ${_meta}; see ${WORK}/armA.out.txt")
endif()
file(READ "${_meta}" _m)
if(NOT _m MATCHES "KEY_FORMAT=3")
  message(SEND_ERROR "arm B: sidecar lacks KEY_FORMAT=3:\n${_m}")
  set(_fail 1)
endif()
if(NOT _m MATCHES "LMDB_HOST=(le|be)(32|64)")
  message(SEND_ERROR "arm B: sidecar lacks LMDB_HOST:\n${_m}")
  set(_fail 1)
endif()
string(REGEX MATCH "LMDB_HOST=[a-z0-9]+" _host_line "${_m}")
# The guard for older binaries: a format-3 sidecar always says NEEDS_REBUILD=1
# (which every pre-format-3 binary refuses), and this binary still opened it
# (arm A walked in index order), because from format 3 the real mark is
# REBUILD_REQUIRED.
if(NOT _m MATCHES "NEEDS_REBUILD=1" OR _m MATCHES "REBUILD_REQUIRED")
  message(SEND_ERROR "arm B: sidecar lacks the older-binary guard (or carries a rebuild mark):\n${_m}")
  set(_fail 1)
endif()

# ---- arm C: a format-2 sidecar is refused, BUILDLMDB clears it ----------------
string(REGEX REPLACE "KEY_FORMAT=3" "KEY_FORMAT=2" _m2 "${_m}")
# A real format-2 sidecar has no guard line and no LMDB_HOST.
string(REGEX REPLACE "NEEDS_REBUILD=1\r?\n" "" _m2 "${_m2}")
string(REGEX REPLACE "LMDB_HOST=[a-z0-9]+\r?\n" "" _m2 "${_m2}")
file(WRITE "${_meta}" "${_m2}")
run_cli(armC1 "USE LK_TIES\nSET ORDER TO TAG K\n${_walk}CLOSE\n" _outC1)
if(NOT _outC1 MATCHES "before key format 3" OR NOT _outC1 MATCHES "run BUILDLMDB")
  message(SEND_ERROR "arm C: a KEY_FORMAT=2 sidecar was not refused; see ${WORK}/armC1.out.txt")
  set(_fail 1)
endif()
run_cli(armC2 "USE LK_TIES\nBUILDLMDB YES\nSET ORDER TO TAG K\n${_walk}CLOSE\n" _outC2)
recnos("${_outC2}" _gotC2)
file(READ "${_meta}" _m3)
if(NOT _m3 MATCHES "KEY_FORMAT=3" OR NOT _gotC2 STREQUAL _wantA)
  message(SEND_ERROR "arm C: BUILDLMDB did not restore format 3 and record order "
                     "(walked [${_gotC2}]); see ${WORK}/armC2.out.txt")
  set(_fail 1)
endif()

# ---- arm D: a sidecar from another kind of machine is refused -----------------
if(_host_line MATCHES "le")
  set(_foreign "LMDB_HOST=be64")
else()
  set(_foreign "LMDB_HOST=le64")
endif()
string(REGEX REPLACE "LMDB_HOST=[a-z0-9]+" "${_foreign}" _m4 "${_m3}")
file(WRITE "${_meta}" "${_m4}")
run_cli(armD "USE LK_TIES\nSET ORDER TO TAG K\n${_walk}CLOSE\n" _outD)
if(NOT _outD MATCHES "different kind of machine")
  message(SEND_ERROR "arm D: a foreign LMDB_HOST was not refused; see ${WORK}/armD.out.txt")
  set(_fail 1)
endif()

# ---- arm E: a tag BUILDLMDB cannot build does not hold back the stamp ---------
# Found by the Grimwood upgrade sweep, 2026-12-09: a container with one tag
# LMDB cannot hold (here a 600-byte key; in the tree, tags naming no field) was
# rebuilt everywhere else but never stamped, so it stayed refused for good and
# BUILDLMDB -- the advice in the refusal -- could not clear it. Now the tag's
# LMDB data is removed and named, the container is stamped, the good tag opens
# and the bad one refuses at SET ORDER.
run_cli(armE "CREATE X64 LK_BIG (K C(1), BIG C(600))\nUSE LK_BIG\nAPPEND BLANK\nREPLACE K WITH \"b\"\nAPPEND BLANK\nREPLACE K WITH \"a\"\nINDEX ON K TAG K\nINDEX ON BIG TAG BIG\nCLOSE\nUSE LK_BIG\nBUILDLMDB YES\nSET ORDER TO TAG K\nGO TOP\n? \"TOP=\" + LTRIM(STR(RECNO()))\nSET ORDER TO TAG BIG\nCLOSE\n" _outE)
file(READ "${WORK}/data/indexes/LK_BIG.cdx.meta" _mE)
if(NOT _mE MATCHES "KEY_FORMAT=3")
  message(SEND_ERROR "arm E: a container with an unbuildable tag was not stamped format 3; see ${WORK}/armE.out.txt")
  set(_fail 1)
endif()
if(NOT _outE MATCHES "tag BIG cannot be built in LMDB" OR NOT _outE MATCHES "TOP=2"
   OR NOT _outE MATCHES "tag 'BIG' is not built")
  message(SEND_ERROR "arm E: expected BIG named, TOP=2 under tag K, and BIG refused; see ${WORK}/armE.out.txt")
  set(_fail 1)
endif()

if(_fail)
  message(FATAL_ERROR "LMDB KEY FORMAT: FAIL")
endif()
message(STATUS "LMDB KEY FORMAT: PASS (ties in record order; stamp; format-2 and foreign-host refusals; unbuildable tag)")
