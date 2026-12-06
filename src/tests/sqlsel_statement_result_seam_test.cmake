# @dottalk.file v1
# subsystem: sqlsel
# layer: test
# owns: WM-2 statement result seam end-to-end check
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: experimental
#
# WM-2 (AIF-177, scoping doc s12). Runs the REAL CLI on a throwaway data root and
# reads the structured StatementResult that X64BASE_SQLSEL_RESULT_TRACE writes to
# stderr: statement kind, exact rows-affected, and each diagnostic's SQLSTATE.
# Transcripts are graded elsewhere (the 18 SQLSEL specs); this grades categories.
#
# Usage: cmake -DDOTTALKPP=<exe> -DWORK=<scratch dir> -P <this file>
#
# The exe is copied with its sibling shared libraries into WORK/bin so that the
# CLI's data-root search (nearest "data" folder up from the exe) finds WORK/data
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

file(WRITE "${WORK}/data/scripts/wm2_seam.dts" [=[
SET ECHO OFF
STOP_ON_ERROR OFF
CLOSE ALL
CREATE X64 WM2T (ID N(4,0), NAME C(8) NULL, CODE C(4))
CLOSE
USE WM2T
SQLSEL INSERT INTO WM2T (ID,NAME,CODE) VALUES (1,'alpha','A')
SQLSEL INSERT INTO WM2T (ID,CODE) VALUES (2,'ABCDEFGHIJ')
SQLSEL INSERT INTO WM2T (ID,CODE) VALUES (NULL,'B')
SQLSEL INSERT INTO NOPE (ID) VALUES (1)
SQLSEL INSERT INTO WM2T (BOGUS) VALUES (1)
SQLSEL DELETE FROM WM2T
SQLSEL INSERT WM2T
SQLSEL UPDATE WM2T SET NAME = 'beta' WHERE ID = 1
SQLSEL COMMIT
SET MODE SQL
BEGIN
INSERT INTO WM2T (ID,CODE) VALUES (3,'C'),(4,'D')
BEGIN
ROLLBACK
QUIT
]=])

set(ENV{X64BASE_SQLSEL_RESULT_TRACE} "1")
execute_process(
  COMMAND "${WORK}/bin/${_exe_name}" --script "${WORK}/data/scripts/wm2_seam.dts"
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
  message(FATAL_ERROR "WM2_SEAM: the CLI did not take the throwaway data root ${WORK}/data; see ${WORK}/stdout.txt")
endif()

# Each entry must appear in stderr, in this order. A case is its kind line
# followed by the diagnostic that carries its category.
set(_expect
  "kind=RowCount affected=1"
  "01000 info SQLSEL: INSERT affected 1 row(s)"
  "kind=Refused affected=0"
  "22001 error SQLSEL: INSERT refused -- value for 'CODE' exceeds"
  "kind=Refused affected=0"
  "23000 error SQLSEL: INSERT refused -- ID: NULL cannot be stored"
  "kind=Refused affected=0"
  "42S02 error SQLSEL: table 'NOPE' is not open"
  "kind=Refused affected=0"
  "42S22 error SQLSEL: INSERT column 'BOGUS' was not found"
  "kind=Refused affected=0"
  "0A000 error SQLSEL: DELETE without WHERE is refused."
  "kind=Refused affected=0"
  "42000 error SQLSEL: INSERT requires INTO"
  "kind=RowCount affected=1"
  "01000 info SQLSEL: UPDATE affected 1 row(s)"
  "kind=Refused affected=0"
  "25000 error SQLSEL: no SQL transaction is active."
  "kind=TransactionControl affected=0"
  "01000 info SQLSEL: transaction begun"
  "kind=RowCount affected=2"
  "01000 info SQLSEL: INSERT staged 2 row(s) in the active transaction."
  "kind=Refused affected=0"
  "25000 error SQLSEL: BEGIN refused -- a SQL transaction is already active."
  "kind=TransactionControl affected=0"
  "01000 info SQLSEL: transaction rolled back.")

set(_rest "${_err}")
set(_n 0)
foreach(_e IN LISTS _expect)
  math(EXPR _n "${_n} + 1")
  string(FIND "${_rest}" "${_e}" _pos)
  if(_pos LESS 0)
    message(FATAL_ERROR "WM2_SEAM: FAIL at expectation ${_n}: '${_e}' not found (in order) in ${WORK}/stderr.txt")
  endif()
  string(LENGTH "${_e}" _len)
  math(EXPR _next "${_pos} + ${_len}")
  string(SUBSTRING "${_rest}" ${_next} -1 _rest)
endforeach()

# The trace must not leak into stdout: graded transcripts stay byte-identical.
string(FIND "${_out}" "SQLSEL RESULT:" _leak)
if(NOT _leak LESS 0)
  message(FATAL_ERROR "WM2_SEAM: the result trace reached stdout")
endif()

message(STATUS "WM2_SEAM: PASS -- ${_n} of ${_n} expectations, in order")
