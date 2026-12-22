# @dottalk.file v1
# subsystem: xindex
# layer: test
# owns: LMDB key format 3 -- equal keys in record order, the refusals, and the deleted-rows stamp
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
# DQ-0213 step 4c (owner card "Simple stamp line", 2026-12-21 PT): a full
# BUILDLMDB and a brand-new container write DELETED_ROWS_KEYED=1 (every row is
# keyed, deleted rows too, ruling D1). arms B and C check the stamp, and:
#   arm G  narrowing: on a stamped index with deleted rows, COUNT FOR under SET
#                     DELETED OFF narrows and counts the deleted rows, with the
#                     same answers as SET OPTIMIZE OFF
#   arm F  unstamped: the same sidecar without the line (as an older binary
#                     rewrites it) opens, and narrowing declines under SET
#                     DELETED OFF with the same answers
#
# DQ-0250 step 2 (2026-12-22 PT): a table with a T field stamps KEY_FORMAT=4;
# every other table keeps 3 (arms B and C).
#   arm T  datetime : the stamp and the older-binary guard; order within a day;
#                     a format-3 sidecar over a T tag is refused naming the
#                     field, and BUILDLMDB clears it; with only a C tag built
#                     the same sidecar opens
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
if(NOT _m MATCHES "DELETED_ROWS_KEYED=1")
  message(SEND_ERROR "arm B: sidecar lacks the deleted-rows stamp DELETED_ROWS_KEYED=1:\n${_m}")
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
string(REGEX REPLACE "DELETED_ROWS_KEYED=1\r?\n" "" _m2 "${_m2}")
file(WRITE "${_meta}" "${_m2}")
run_cli(armC1 "USE LK_TIES\nSET ORDER TO TAG K\n${_walk}CLOSE\n" _outC1)
if(NOT _outC1 MATCHES "before key format 3" OR NOT _outC1 MATCHES "run BUILDLMDB")
  message(SEND_ERROR "arm C: a KEY_FORMAT=2 sidecar was not refused; see ${WORK}/armC1.out.txt")
  set(_fail 1)
endif()
run_cli(armC2 "USE LK_TIES\nBUILDLMDB YES\nSET ORDER TO TAG K\n${_walk}CLOSE\n" _outC2)
recnos("${_outC2}" _gotC2)
file(READ "${_meta}" _m3)
if(NOT _m3 MATCHES "KEY_FORMAT=3" OR NOT _m3 MATCHES "DELETED_ROWS_KEYED=1" OR NOT _gotC2 STREQUAL _wantA)
  message(SEND_ERROR "arm C: BUILDLMDB did not restore format 3, the stamp and record order "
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

# ---- arm G: narrowing with deleted rows visible on a stamped index -----------
# 200 rows, N = MOD(RECNO(), 10), every 4th row deleted. Under SET DELETED OFF
# N = 4 holds 20 rows (10 of them deleted), N > 6 holds 60 (15 deleted).
set(_g "CREATE X64 LK_DEL (N N(6))\nUSE LK_DEL\n")
foreach(_i RANGE 1 200)
  string(APPEND _g "APPEND BLANK\nREPLACE N WITH MOD(RECNO(), 10)\n")
endforeach()
string(APPEND _g "DELETE FOR MOD(RECNO(), 4) = 0\nINDEX ON N TAG N\nCLOSE\n")
string(APPEND _g "USE LK_DEL\nBUILDLMDB YES\nSET ORDER TO 0\n")
# COUNT prints the count on its own line, after the SET OPTIMIZE REPORT line.
set(_gq "SET OPTIMIZE REPORT ON\nSET DELETED OFF\n? \"G1\"\nCOUNT FOR N = 4\n? \"G2\"\nCOUNT FOR N > 6\nSET DELETED ON\n? \"G3\"\nCOUNT FOR N = 4\nCLOSE\n")
set(_gwant "G1\r?\n[^\n]*\r?\n20\r?\n" "G2\r?\n[^\n]*\r?\n60\r?\n" "G3\r?\n[^\n]*\r?\n10\r?\n")
run_cli(armG1 "${_g}SET OPTIMIZE ON\n${_gq}" _outG1)
run_cli(armG2 "USE LK_DEL\nSET ORDER TO 0\nSET OPTIMIZE OFF\n${_gq}" _outG2)
foreach(_v IN LISTS _gwant)
  if(NOT _outG1 MATCHES "${_v}" OR NOT _outG2 MATCHES "${_v}")
    message(SEND_ERROR "arm G: want the count after ${_v} with SET OPTIMIZE ON and OFF; see ${WORK}/armG1.out.txt, armG2.out.txt")
    set(_fail 1)
  endif()
endforeach()
string(REGEX MATCHALL "index narrowed to [0-9]+ candidate rows" _gn "${_outG1}")
list(LENGTH _gn _gn_count)
if(NOT _gn_count EQUAL 3)
  message(SEND_ERROR "arm G: want 3 narrowed COUNTs on a stamped index (2 under SET DELETED OFF), got ${_gn_count}; see ${WORK}/armG1.out.txt")
  set(_fail 1)
endif()

# ---- arm F: without the stamp, narrowing declines under SET DELETED OFF ------
set(_metaG "${WORK}/data/indexes/LK_DEL.cdx.meta")
file(READ "${_metaG}" _mG)
string(REGEX REPLACE "DELETED_ROWS_KEYED=1\r?\n" "" _mF "${_mG}")
file(WRITE "${_metaG}" "${_mF}")
run_cli(armF "USE LK_DEL\nSET ORDER TO 0\nSET OPTIMIZE ON\n${_gq}" _outF)
string(REGEX MATCHALL "index narrowed to [0-9]+ candidate rows" _fn "${_outF}")
list(LENGTH _fn _fn_count)
if(NOT _outF MATCHES "no deleted-rows stamp" OR NOT _fn_count EQUAL 1)
  message(SEND_ERROR "arm F: an unstamped index did not decline under SET DELETED OFF (and narrow under ON); see ${WORK}/armF.out.txt")
  set(_fail 1)
endif()
foreach(_v IN LISTS _gwant)
  if(NOT _outF MATCHES "${_v}")
    message(SEND_ERROR "arm F: want the count after ${_v}; see ${WORK}/armF.out.txt")
    set(_fail 1)
  endif()
endforeach()

# ---- arm T: a datetime field ---------------------------------------------------
set(_tw "SET ORDER TO TAG S\nGO TOP\n? \"TIE=\" + LTRIM(STR(RECNO()))\nSKIP\n? \"TIE=\" + LTRIM(STR(RECNO()))\nCLOSE\n")
run_cli(armT1 "CREATE X64 LK_DT (K C(1), S T)\nUSE LK_DT\nAPPEND BLANK\nREPLACE K WITH \"b\"\nREPLACE S WITH \"20240115180000\"\nAPPEND BLANK\nREPLACE K WITH \"a\"\nREPLACE S WITH \"20240115060000\"\nINDEX ON S TAG S\n${_tw}" _outT1)
recnos("${_outT1}" _gotT1)
set(_metaT "${WORK}/data/indexes/LK_DT.cdx.meta")
file(READ "${_metaT}" _mT)
if(NOT _gotT1 STREQUAL "2;1" OR NOT _mT MATCHES "KEY_FORMAT=4" OR NOT _mT MATCHES "NEEDS_REBUILD=1"
   OR NOT _mT MATCHES "REBUILD_REQUIRED=1" OR _mT MATCHES "REINDEX_REQUIRED")
  message(SEND_ERROR "arm T: want records 2;1 and a guarded KEY_FORMAT=4 stamp, got [${_gotT1}]; see ${WORK}/armT1.out.txt:\n${_mT}")
  set(_fail 1)
endif()
string(REGEX REPLACE "KEY_FORMAT=4" "KEY_FORMAT=3" _mT3 "${_mT}")
string(REGEX REPLACE "REBUILD_REQUIRED=1\r?\n" "" _mT3 "${_mT3}")
file(WRITE "${_metaT}" "${_mT3}")
run_cli(armT2 "USE LK_DT\n${_tw}" _outT2)
if(NOT _outT2 MATCHES "datetime field S built before key format 4" OR NOT _outT2 MATCHES "run BUILDLMDB")
  message(SEND_ERROR "arm T: a format-3 sidecar over a T tag was not refused; see ${WORK}/armT2.out.txt")
  set(_fail 1)
endif()
run_cli(armT3 "USE LK_DT\nBUILDLMDB YES\n${_tw}" _outT3)
recnos("${_outT3}" _gotT3)
file(READ "${_metaT}" _mT)
if(NOT _gotT3 STREQUAL "2;1" OR NOT _mT MATCHES "KEY_FORMAT=4")
  message(SEND_ERROR "arm T: BUILDLMDB did not restore format 4 (walked [${_gotT3}]); see ${WORK}/armT3.out.txt")
  set(_fail 1)
endif()
run_cli(armT4 "CREATE X64 LK_DC (K C(1), S T)\nUSE LK_DC\nAPPEND BLANK\nREPLACE K WITH \"b\"\nAPPEND BLANK\nREPLACE K WITH \"a\"\nINDEX ON K TAG K\nCLOSE\n" _outT4)
file(READ "${WORK}/data/indexes/LK_DC.cdx.meta" _mC)
string(REGEX REPLACE "KEY_FORMAT=4" "KEY_FORMAT=3" _mC "${_mC}")
string(REGEX REPLACE "REBUILD_REQUIRED=1\r?\n" "" _mC "${_mC}")
file(WRITE "${WORK}/data/indexes/LK_DC.cdx.meta" "${_mC}")
run_cli(armT5 "USE LK_DC\nSET ORDER TO TAG K\nGO TOP\n? \"TIE=\" + LTRIM(STR(RECNO()))\nCLOSE\n" _outT5)
recnos("${_outT5}" _gotT5)
if(NOT _gotT5 STREQUAL "2")
  message(SEND_ERROR "arm T: a format-3 index with no T tag did not open (got [${_gotT5}]); see ${WORK}/armT5.out.txt")
  set(_fail 1)
endif()

if(_fail)
  message(FATAL_ERROR "LMDB KEY FORMAT: FAIL")
endif()
message(STATUS "LMDB KEY FORMAT: PASS (ties in record order; stamp; format-2 and foreign-host refusals; unbuildable tag; deleted-rows stamp and narrowing; datetime format 4)")
