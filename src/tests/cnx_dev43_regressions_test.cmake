# @dottalk.file v1
# subsystem: index
# layer: test
# owns: CNX on the vdisk (F7), ADDTAG on a built container (F8), keyed SEEK under CNX, and CNX WALK/TRACE on short runs, DEV-43
# project: project.x64base.runtime
# lane: XIDX-TXN-02
# owner: member.derald
# status: experimental
#
# DEV-43 section 12 findings F7 and F8, and section 9 (keyed SEEK), 2026-12-08.
#   F7: CNX CREATE made a container in RAM, then CNX ADDTAG, REBUILD and SET CNX
#       said "file not found" -- they tested existence with plain fs::exists.
#   F8: CNX ADDTAG on a container with a built tag grew the tag directory over
#       the first RUN1 block ([CNX READ FAILED] tag=LNAME root=4192).
#   s9: SEEK under a CNX order walked the table in physical order and never
#       gave a SET NEAR candidate; INDEXSEEK printed 0. Both now binary-search
#       the permutation on live values (CnxBackend::lowerBoundLive).
#   WALK (2026-12-30, found by Codex): CNX WALK and TRACE read a fixed 256 bytes,
#       so a tag of 55 rows or fewer at the end of the file said READ FAILED,
#       and with eight 2-row tags BODY printed the next block's header.
# The first three arms run the SAME three scripts the curated suite grades (REGRESSION specs
# CNX_VDISK, CNX_ADDTAG and CNX_SEEK), copied from dottalkpp/data/scripts, so
# the suite and CTest cannot drift apart. Negative control, Windows 2026-12-08,
# the same tree built with the F7/F8 fix files at HEAD: CV_T1/T3/T4/T6 read
# .F. (T2/T5 are .T. by coincidence of physical order), CA_T1 read .F., and the
# addtag arm printed "[CNX READ FAILED]" five times. Before keyed SEEK, CS_T5
# and CS_T12 read .F. and INDEXSEEK printed 0 for all three lookups.
#
# Usage: cmake -DDOTTALKPP=<exe> -DWORK=<scratch dir> -DSCRIPTS=<scripts dir> -P <this file>
# The exe is copied into WORK/bin so the CLI's data-root search finds WORK/data
# and never the developer's runtime store.

if(NOT DOTTALKPP OR NOT WORK OR NOT SCRIPTS)
  message(FATAL_ERROR "need -DDOTTALKPP=<exe> -DWORK=<dir> -DSCRIPTS=<dir>")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/bin")
foreach(_d dbf indexes lmdb workspaces schemas projects scripts tests help logs sys tmp ram)
  file(MAKE_DIRECTORY "${WORK}/data/${_d}")
endforeach()
get_filename_component(_exe_dir "${DOTTALKPP}" DIRECTORY)
get_filename_component(_exe_name "${DOTTALKPP}" NAME)
file(GLOB _libs "${_exe_dir}/*.dll" "${_exe_dir}/*.so" "${_exe_dir}/*.so.*" "${_exe_dir}/*.dylib")
file(COPY "${DOTTALKPP}" ${_libs} DESTINATION "${WORK}/bin")
# mem.dts is what "DO mem" runs (VDISK MOUNT); the other three are the arms.
file(COPY "${SCRIPTS}/mem.dts" "${SCRIPTS}/cnx_vdisk_regression.dts"
          "${SCRIPTS}/cnx_addtag_regression.dts" "${SCRIPTS}/cnx_seek_regression.dts"
     DESTINATION "${WORK}/data/scripts")

set(_cnx_vdisk_regression
  CV_T1_rebuild_on_vdisk_top_is_ANDERSON CV_T2_realtime_top_is_AAAAA
  CV_T3_second_is_ANDERSON CV_T4_bottom_is_ZEBRA
  CV_T5_rebuild_agrees_top_is_AAAAA CV_T6_reopen_in_ram_second_is_AAAAB)
set(_cnx_addtag_regression
  CA_T1_lname_survives_addtag_top_is_ANDERSON CA_T2_lname_survives_addtag_bottom_is_ZEBRA
  CA_T3_new_sid_tag_builds_top_is_10 CA_T4_lname_after_rebuild_top_is_ANDERSON
  CA_T5_second_growth_lname_top_is_ANDERSON CA_T6_second_growth_sid_top_is_10
  CA_T7_third_tag_builds_top_is_AUSTIN)
set(_cnx_seek_regression
  CS_T1_dup_lands_lowest_recno_AUSTIN CS_T2_case_blind_AUSTIN
  CS_T3_first_in_order_SEATTLE CS_T4_miss_parks_at_eof
  CS_T5_near_next_value_AUSTIN CS_T6_deleted_dup_skipped_CHICAGO
  CS_T7_realtime_edit_found_ELPASO CS_T8_replaced_value_misses_eof
  CS_T9_numeric_tag_BOSTON CS_T10_numeric_by_value_BOSTON
  CS_T11_off_tag_field_scans_SMITH CS_T12_desc_near_MILLER)

set(_n 0)
foreach(_script cnx_vdisk_regression cnx_addtag_regression cnx_seek_regression)
  execute_process(
    COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/${_script}.dts"
    WORKING_DIRECTORY "${WORK}/data"
    RESULT_VARIABLE _rc
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _err
    TIMEOUT 120)
  file(WRITE "${WORK}/${_script}.stdout.txt" "${_out}")
  file(WRITE "${WORK}/${_script}.stderr.txt" "${_err}")
  foreach(_m IN LISTS _${_script})
    math(EXPR _n "${_n} + 1")
    string(FIND "${_out}" "${_m}:.T." _pos)
    if(_pos LESS 0)
      message(FATAL_ERROR "CNX_DEV43: FAIL at ${_m}; see ${WORK}/${_script}.stdout.txt")
    endif()
  endforeach()
  foreach(_bad "CNX READ FAILED" "file not found")
    string(FIND "${_out}" "${_bad}" _pos)
    if(NOT _pos LESS 0)
      message(FATAL_ERROR "CNX_DEV43: ${_script} printed '${_bad}'; see ${WORK}/${_script}.stdout.txt")
    endif()
  endforeach()
endforeach()

# INDEXSEEK prints its answer; the three lines must appear in this order.
file(READ "${WORK}/cnx_seek_regression.stdout.txt" _seek_out)
set(_from 0)
foreach(_want "INDEXSEEK(): 4" "INDEXSEEK(): 0" "INDEXSEEK(): 2")
  string(SUBSTRING "${_seek_out}" ${_from} -1 _rest)
  string(FIND "${_rest}" "${_want}" _pos)
  if(_pos LESS 0)
    message(FATAL_ERROR "CNX_DEV43: missing '${_want}' (in order); see ${WORK}/cnx_seek_regression.stdout.txt")
  endif()
  math(EXPR _from "${_from} + ${_pos} + 1")
  math(EXPR _n "${_n} + 1")
endforeach()

# CNX WALK/TRACE on short runs. One tag of N rows ends the file 32 + 4N bytes
# after its block starts: 55 rows is the last count a 256-byte read failed on.
set(_walk "STOP_ON_ERROR OFF\nCLOSE ALL\n")
foreach(_rows 2 55 56)
  string(APPEND _walk "CREATE X64 CNXW${_rows} (A N(6,0))\nAPPEND ${_rows}\n"
         "REPLACE ALL A WITH RECNO()\nCNX CREATE\nCNX ADDTAG A\nSET CNX\nREBUILD\n"
         "CNX WALK A\nCNX TRACE A\nCLOSE\nERASE CNXW${_rows} CONFIRM\n")
endforeach()
string(APPEND _walk "CREATE X64 CNXW8 (A N(6,0), B N(6,0), C N(6,0), D N(6,0), "
       "E N(6,0), F N(6,0), G N(6,0), H N(6,0))\nAPPEND 2\nREPLACE ALL A WITH RECNO()\nCNX CREATE\n")
foreach(_tag A B C D E F G H)
  string(APPEND _walk "CNX ADDTAG ${_tag}\n")
endforeach()
string(APPEND _walk "SET CNX\nREBUILD\n")
foreach(_tag A B C D E F G H)
  string(APPEND _walk "CNX WALK ${_tag}\n")
endforeach()
string(APPEND _walk "CLOSE\nERASE CNXW8 CONFIRM\n")
file(WRITE "${WORK}/cnx_walk.dts" "${_walk}")
execute_process(
  COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/cnx_walk.dts"
  WORKING_DIRECTORY "${WORK}/data"
  OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 120)
file(WRITE "${WORK}/cnx_walk.stdout.txt" "${_out}")
file(WRITE "${WORK}/cnx_walk.stderr.txt" "${_err}")
string(FIND "${_out}" "READ FAILED" _pos)
if(NOT _pos LESS 0)
  message(FATAL_ERROR "CNX_DEV43: CNX WALK printed READ FAILED on a good index; see ${WORK}/cnx_walk.stdout.txt")
endif()
# count, text: 2 rows (WALK and TRACE, plus the eight tags), then 55 and 56 rows.
foreach(_want "10;recs=2 run_bytes=40" "2;recs=55 run_bytes=252" "2;recs=56 run_bytes=256"
              "10;first_u32=1,2[\r\n]" "4;first_u32=1,2,3,4,5,6,7,8[\r\n]")
  list(GET _want 0 _count)
  list(GET _want 1 _text)
  string(REGEX MATCHALL "${_text}" _hits "${_out}")
  list(LENGTH _hits _found)
  if(NOT _found EQUAL _count)
    message(FATAL_ERROR "CNX_DEV43: CNX WALK gave '${_text}' ${_found} time(s), not ${_count}; see ${WORK}/cnx_walk.stdout.txt")
  endif()
  math(EXPR _n "${_n} + 1")
endforeach()

# The disk arms must not take the developer's store, and they erase their tables.
file(GLOB_RECURSE _leak "${WORK}/data/*CNXADR*" "${WORK}/data/*CNXSK*" "${WORK}/data/*CNXW*")
if(_leak)
  message(FATAL_ERROR "CNX_DEV43: a disposable table was left behind (the scripts erase them): ${_leak}")
endif()

message(STATUS "CNX_DEV43: PASS -- ${_n} of ${_n} checks")
