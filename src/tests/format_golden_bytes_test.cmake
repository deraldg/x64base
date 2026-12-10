# @dottalk.file v1
# subsystem: xbase
# layer: test
# owns: the golden bytes of every on-disk format the engine writes, compared byte for byte
# project: project.x64base.mainframe
# lane: AIF-186
# owner: member.derald
# status: experimental
#
# AIF-186 ruling M-a (owner "go", 2026-12-09): before any byte-order change,
# record the bytes every format writes on x86, so each later format branch can
# prove it changed NO byte. Scoping: docs/maintenance/X64BASE_MAINFRAME_PORT_SCOPING_V1.md
# sections 6 and 11.1.
#
# The CLI writes each format from fixed inputs into a throwaway data root, then
# every file it produced is compared with the checked-in fixture of the same
# name under src/tests/fixtures/golden_formats/<set>/. A file that is missing,
# extra, or different outside its declared volatile bytes fails the test.
#
# VOLATILE BYTES are declared in golden_formats/masks.cmake, one entry per field
# that holds a clock value, a random id or a process id, each with the source
# line that writes it. They are compared as "any value", never skipped silently:
# the mask list IS the record of what is not reproducible.
#
# LMDB data files are excluded by design: they are platform-local (ruling M-d,
# scoping section 5); the .cdx container and its .meta sidecar are compared.
#
# TEXT SIDECARS (*.meta) record the table's absolute path, which depends on
# where the test runs. They are compared as text after the throwaway data root
# is replaced by the token <ROOT> and backslashes by slashes, and stored that
# way in the fixture.
#
# Usage:
#   cmake -DDOTTALKPP=<exe> -DWORK=<dir> -DFIXTURES=<dir> -DSET=<tables|indexes> -P <this file>
#   add -DCAPTURE=ON to (re)write the fixtures instead of comparing (baseline only).

if(NOT DOTTALKPP OR NOT WORK OR NOT FIXTURES OR NOT SET)
  message(FATAL_ERROR "need -DDOTTALKPP=<exe> -DWORK=<dir> -DFIXTURES=<dir> -DSET=<tables|indexes>")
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

# ---- fixed inputs ---------------------------------------------------------
set(_s "SET ECHO OFF\nSTOP_ON_ERROR OFF\nCLOSE ALL\n")
if(SET STREQUAL "tables")
  string(APPEND _s
    # dBASE III: C, N, D, L
    "SELECT 0\nCREATE DBASE GB_DB3 (ID N(6,0), NAME C(12), BORN D, OK L)\n"
    "APPEND BLANK\nREPLACE ID WITH 1\nREPLACE NAME WITH \"ALPHA\"\nREPLACE BORN WITH CTOD(\"01/02/2003\")\nREPLACE OK WITH .T.\n"
    "APPEND BLANK\nREPLACE ID WITH -42\nREPLACE NAME WITH \"BETA\"\nREPLACE OK WITH .F.\n"
    "APPEND BLANK\nREPLACE ID WITH 999999\nREPLACE NAME WITH \"GAMMA\"\nDELETE\n"
    "CLOSE\n"
    # FoxPro 2.6 with an empty memo: the FPT header bytes
    "SELECT 0\nCREATE FOX26 GB_F26 (ID N(4,0), NOTE M)\n"
    "APPEND BLANK\nREPLACE ID WITH 7\nCLOSE\n"
    # VFP: the binary field codecs I, B, Y, T plus C and an empty memo
    "SELECT 0\nCREATE VFP GB_VFP (ID I, AMT B, PRICE Y, STAMP T, NAME C(10), NOTE M)\n"
    "APPEND BLANK\nREPLACE ID WITH 305419896\nREPLACE AMT WITH 1234.5\nREPLACE PRICE WITH 12.3456\n"
    "REPLACE STAMP WITH \"20030102030405\"\nREPLACE NAME WITH \"VFPROW\"\n"
    "APPEND BLANK\nREPLACE ID WITH -2\nREPLACE AMT WITH -0.25\nREPLACE PRICE WITH -1\n"
    "CLOSE\n"
    # x64: the 64-bit header, field meta, and a DTX memo object
    "SELECT 0\nCREATE X64 GB_X64 (ID I, NAME C(12), AMT N(10,2), NOTE M)\n"
    "APPEND BLANK\nREPLACE ID WITH 1\nREPLACE NAME WITH \"XROW1\"\nREPLACE AMT WITH 12.5\nREPLACE NOTE WITH \"first memo\"\n"
    "APPEND BLANK\nREPLACE ID WITH 2\nREPLACE NAME WITH \"XROW2\"\nREPLACE AMT WITH -3.75\nREPLACE NOTE WITH \"second memo, a little longer\"\n"
    "CLOSE\n")
elseif(SET STREQUAL "indexes")
  string(APPEND _s
    "SELECT 0\nCREATE DBASE GI_DB3 (ID N(6,0), NAME C(12))\n"
    "APPEND BLANK\nREPLACE ID WITH 30\nREPLACE NAME WITH \"CHARLIE\"\n"
    "APPEND BLANK\nREPLACE ID WITH 10\nREPLACE NAME WITH \"ALPHA\"\n"
    "APPEND BLANK\nREPLACE ID WITH 20\nREPLACE NAME WITH \"BRAVO\"\n"
    # INX on a dBASE table: the default 2INX and the older 1INX layout
    "INDEX ON NAME TAG GI_NAME2\nINDEX ON ID TAG GI_ID1 1INX\nCLOSE\n"
    "SELECT 0\nUSE GI_DB3\n"
    # CNX on a dBASE table, two tags
    "CNX CREATE\nCNX ADDTAG NAME\nCNX ADDTAG ID\nREBUILD\nCLOSE\n"
    # structural CDX on an x64 table (INDEX ON ... TAG, owner ruling 2026-12-06)
    "SELECT 0\nCREATE X64 GI_X64 (ID I, NAME C(12))\n"
    "APPEND BLANK\nREPLACE ID WITH 3\nREPLACE NAME WITH \"CHARLIE\"\n"
    "APPEND BLANK\nREPLACE ID WITH 1\nREPLACE NAME WITH \"ALPHA\"\n"
    "INDEX ON NAME TAG NAME\nCLOSE\n")
else()
  message(FATAL_ERROR "SET must be tables or indexes")
endif()
string(APPEND _s "QUIT\n")
file(WRITE "${WORK}/data/scripts/golden.dts" "${_s}")

execute_process(
  COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/golden.dts"
  WORKING_DIRECTORY "${WORK}/data"
  RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err TIMEOUT 120)
file(WRITE "${WORK}/stdout.txt" "${_out}")
file(WRITE "${WORK}/stderr.txt" "${_err}")

# ---- collect what the CLI wrote -------------------------------------------
file(GLOB_RECURSE _all RELATIVE "${WORK}/data" "${WORK}/data/*")
set(_produced "")
foreach(_f IN LISTS _all)
  if(_f MATCHES "^(scripts|logs|tmp|sys|help)/")
    continue()
  endif()
  if(_f MATCHES "\\.(mdb|lck|lock)$" OR _f MATCHES "(^|/)lock\\.mdb$" OR _f MATCHES "(^|/)data\\.mdb$")
    continue()   # LMDB: platform-local (M-d)
  endif()
  string(TOUPPER "${_f}" _fu)
  if(NOT _fu MATCHES "/?G[BI]_")
    continue()   # only the files this test made
  endif()
  list(APPEND _produced "${_f}")
endforeach()
list(SORT _produced)
if(NOT _produced)
  message(FATAL_ERROR "GOLDEN(${SET}): the CLI wrote no files; see ${WORK}/stdout.txt")
endif()

# Text sidecars: replace the data root (both slash forms) with <ROOT>.
file(TO_NATIVE_PATH "${WORK}/data" _root_native)
function(golden_normalize_text in_path out_var)
  file(READ "${in_path}" _t)
  string(REPLACE "${_root_native}" "<ROOT>" _t "${_t}")
  string(REPLACE "${WORK}/data" "<ROOT>" _t "${_t}")
  string(REPLACE "\\" "/" _t "${_t}")   # one path separator on every platform
  # LMDB_HOST names the machine that built the LMDB env ("le64", "be64"):
  # platform-local by design (AIF-186 ruling M-d), so it is not a golden byte.
  string(REGEX REPLACE "LMDB_HOST=[A-Za-z0-9]+" "LMDB_HOST=<HOST>" _t "${_t}")
  set(${out_var} "${_t}" PARENT_SCOPE)
endfunction()

if(CAPTURE)
  file(REMOVE_RECURSE "${FIXTURES}/${SET}")
  foreach(_f IN LISTS _produced)
    get_filename_component(_dir "${FIXTURES}/${SET}/${_f}" DIRECTORY)
    file(MAKE_DIRECTORY "${_dir}")
    if(_f MATCHES "[.]meta$")
      golden_normalize_text("${WORK}/data/${_f}" _txt)
      file(WRITE "${FIXTURES}/${SET}/${_f}" "${_txt}")
    else()
      file(COPY_FILE "${WORK}/data/${_f}" "${FIXTURES}/${SET}/${_f}")
    endif()
  endforeach()
  string(REPLACE ";" "\n" _list "${_produced}")
  file(WRITE "${FIXTURES}/${SET}.files" "${_list}\n")
  message(STATUS "GOLDEN(${SET}): CAPTURED ${FIXTURES}/${SET}")
  return()
endif()

# ---- compare ----------------------------------------------------------------
include("${FIXTURES}/masks.cmake")   # defines GOLDEN_MASKS: "<file regex>|<offset>|<length>|<why>" entries

file(STRINGS "${FIXTURES}/${SET}.files" _expected)
list(SORT _expected)
if(NOT "${_expected}" STREQUAL "${_produced}")
  message(FATAL_ERROR "GOLDEN(${SET}): file set differs.\n  expected: ${_expected}\n  produced: ${_produced}")
endif()

set(_n 0)
set(_masked 0)
foreach(_f IN LISTS _produced)
  if(_f MATCHES "[.]meta$")
    golden_normalize_text("${WORK}/data/${_f}" _gt)
    file(READ "${FIXTURES}/${SET}/${_f}" _wt)
    if(NOT _gt STREQUAL _wt)
      message(FATAL_ERROR "GOLDEN(${SET}): text sidecar ${_f} differs.
--- got ---
${_gt}
--- fixture ---
${_wt}")
    endif()
    math(EXPR _n "${_n} + 1")
    continue()
  endif()
  file(READ "${WORK}/data/${_f}" _got HEX)
  file(READ "${FIXTURES}/${SET}/${_f}" _want HEX)
  string(LENGTH "${_got}" _lg)
  string(LENGTH "${_want}" _lw)
  if(NOT _lg EQUAL _lw)
    math(EXPR _bg "${_lg} / 2")
    math(EXPR _bw "${_lw} / 2")
    message(FATAL_ERROR "GOLDEN(${SET}): ${_f} is ${_bg} bytes, fixture ${_bw}")
  endif()
  foreach(_m IN LISTS GOLDEN_MASKS)
    string(REPLACE "|" ";" _mp "${_m}")
    list(GET _mp 0 _rx)
    list(GET _mp 1 _off)
    list(GET _mp 2 _len)
    if(_f MATCHES "${_rx}")
      math(EXPR _h "${_off} * 2")
      math(EXPR _hl "${_len} * 2")
      math(EXPR _end "${_h} + ${_hl}")
      if(_end GREATER _lg)
        message(FATAL_ERROR "GOLDEN(${SET}): mask ${_m} runs past the end of ${_f}")
      endif()
      string(REPEAT "x" ${_hl} _xx)
      foreach(_v _got _want)
        string(SUBSTRING "${${_v}}" 0 ${_h} _a)
        string(SUBSTRING "${${_v}}" ${_end} -1 _b)
        set(${_v} "${_a}${_xx}${_b}")
      endforeach()
      math(EXPR _masked "${_masked} + 1")
    endif()
  endforeach()
  if(NOT _got STREQUAL _want)
    # report the first differing byte
    set(_i 0)
    while(_i LESS _lg)
      string(SUBSTRING "${_got}" ${_i} 2 _cg)
      string(SUBSTRING "${_want}" ${_i} 2 _cw)
      if(NOT _cg STREQUAL _cw)
        break()
      endif()
      math(EXPR _i "${_i} + 2")
    endwhile()
    math(EXPR _byte "${_i} / 2")
    message(FATAL_ERROR "GOLDEN(${SET}): ${_f} differs at byte ${_byte} (got ${_cg}, fixture ${_cw})")
  endif()
  math(EXPR _n "${_n} + 1")
endforeach()

message(STATUS "GOLDEN(${SET}): PASS -- ${_n} files byte-identical (${_masked} volatile ranges masked)")
