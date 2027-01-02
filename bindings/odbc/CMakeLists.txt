# @dottalk.file v1
# subsystem: bindings
# layer: build
# owns: configure both x64 ODBC driver flavors (Windows DLL; Linux .so for unixODBC, AIF-203)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: cmake -S bindings/odbc -B build/odbc-check -A x64  (Linux: cmake --preset odbc-linux, from bindings/odbc)
# invoked_by: tools/odbc_inspect/CMakeLists.txt
cmake_minimum_required(VERSION 3.21)
# Driver flavor (AIF-177): nolmdb or lmdb, two permanent builds from one
# source. Chosen before project() because the lmdb flavor asks vcpkg (this
# folder's vcpkg.json, feature "lmdb") for a STATIC LMDB, so the driver stays
# one DLL with nothing beside it: Windows looks for a DLL's dependencies beside
# the client program, not beside the driver. Configure the lmdb flavor with
# the vcpkg toolchain, for example
#   cmake -S bindings/odbc -B build/odbc-check-lmdb -A x64 -DX64BASE_ODBC_FLAVOR=lmdb
#     -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
set(X64BASE_ODBC_FLAVOR nolmdb CACHE STRING "Driver flavor: nolmdb (file-backed indexes only) or lmdb")
set_property(CACHE X64BASE_ODBC_FLAVOR PROPERTY STRINGS nolmdb lmdb)
if(NOT X64BASE_ODBC_FLAVOR MATCHES "^(nolmdb|lmdb)$")
  message(FATAL_ERROR "X64BASE_ODBC_FLAVOR must be nolmdb or lmdb, not ${X64BASE_ODBC_FLAVOR}")
endif()
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set(VCPKG_MANIFEST_FEATURES "lmdb" CACHE STRING "vcpkg manifest features for the lmdb flavor")
  # Windows: static LMDB, dynamic CRT. Linux (AIF-203 LX-g): vcpkg's default
  # x64-linux triplet is already static, so the .so does not depend on the
  # distribution's liblmdb version.
  if(NOT DEFINED VCPKG_TARGET_TRIPLET AND CMAKE_HOST_WIN32)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static-md" CACHE STRING "static libraries, dynamic CRT")
  endif()
endif()
project(x64base_odbc_spike LANGUAGES CXX)
# 64-bit only (SQLLEN/SQLULEN are 64-bit; ODBC-X86 is a separate open item).
# Windows builds the DLL against the Windows Driver Manager; Linux (AIF-203 L3)
# builds a .so for unixODBC from the same source.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "The x64base ODBC build requires a 64-bit target")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# AIF-203 L3 (LX-f): on Linux the engine libraries go into a shared object, so
# they need position-independent code, and nothing but the ODBC names may be
# exported (hidden visibility here, version script on the driver below).
if(NOT WIN32)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  set(CMAKE_CXX_VISIBILITY_PRESET hidden)
  set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
endif()
get_filename_component(DOTTALK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
# The index layer. nolmdb (WM-8b, s7.1) builds it the way
# DOTTALK_INDEX_MODE=LEGACY does -- IndexManager and the file-backed providers
# (CNX, INX, native CDX); src/xindex drops lmdb_backend.cpp and nothing links
# LMDB. lmdb (WM-14, s7.5) builds it the way DOTTALK_INDEX_MODE=LMDB does: a
# disk .cdx is an LMDB index again, and xindex links the static LMDB.
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set(DOTTALK_WITH_INDEX ON)
  set(_odbc_with_index 1)
else()
  set(DOTTALK_WITH_INDEX OFF)
  set(_odbc_with_index 0)
endif()
# Driver version (AIF-177, after WM-12). Set here and nowhere else: the
# driver reports it with the flavor through SQLGetInfo (SQL_DRIVER_VER,
# SQL_DBMS_VER as "00.03.0002 nolmdb") and the DLL's file version resource.
# Release notes: RELEASE_NOTES.md.
set(X64BASE_ODBC_VERSION 0.3.17)
string(REPLACE "." ";" _odbc_ver_parts "${X64BASE_ODBC_VERSION}")
list(GET _odbc_ver_parts 0 X64BASE_ODBC_VER_MAJOR)
list(GET _odbc_ver_parts 1 X64BASE_ODBC_VER_MINOR)
list(GET _odbc_ver_parts 2 X64BASE_ODBC_VER_PATCH)
# SQLGetInfo wants ##.##.####, zero-padded.
foreach(_p IN ITEMS "MAJOR;2" "MINOR;2" "PATCH;4")
  list(GET _p 0 _name)
  list(GET _p 1 _width)
  set(_v "${X64BASE_ODBC_VER_${_name}}")
  string(LENGTH "${_v}" _len)
  while(_len LESS _width)
    string(PREPEND _v "0")
    string(LENGTH "${_v}" _len)
  endwhile()
  set(X64BASE_ODBC_VER_${_name}_PAD "${_v}")
endforeach()
add_compile_definitions(DOTTALK_HAS_XINDEX=1 DOTTALK_WITH_INDEX=${_odbc_with_index}
  DOTTALK_COMPONENT_EDU_ESSENTIALS=0 DOTTALK_COMPONENT_LABTALK=0
  DOTTALK_COMPONENT_MAINTENANCE=0 DOTTALK_COMPONENT_EXTERNAL=0 DOTTALK_COMPONENT_DEV=0)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()
include("${DOTTALK_ROOT}/config/build_vectors.cmake")
configure_file("${DOTTALK_ROOT}/config/build_vectors.hpp.in"
  "${CMAKE_BINARY_DIR}/generated/dottalk/build_vectors.hpp" @ONLY)
include_directories("${CMAKE_BINARY_DIR}/generated" "${DOTTALK_ROOT}/include")
add_subdirectory("${DOTTALK_ROOT}/src/xbase" "${CMAKE_BINARY_DIR}/_xbase")
add_subdirectory("${DOTTALK_ROOT}/src/memo" "${CMAKE_BINARY_DIR}/_memo")
add_subdirectory("${DOTTALK_ROOT}/src/xindex" "${CMAKE_BINARY_DIR}/_xindex")
# One SQL core, its source list kept once in cmake/X64baseSqlselCore.cmake and
# shared with the CLI (WM-3e, AIF-177). SQLSEL_CORE_ONLY drops the shell
# adapters and the transaction dispatch.
include("${DOTTALK_ROOT}/cmake/X64baseSqlselCore.cmake")
x64base_add_sqlsel_core(sqlsel_native "${DOTTALK_ROOT}")
# WM-9 (AIF-177): the commit's test-only fault points (X64BASE_ODBC_TEST_CRASH_AT).
# OFF for the shipped driver; the inspection harness turns it on for its build.
option(X64BASE_ODBC_TEST_HOOKS "Compile the commit's test-only crash points" OFF)
if(X64BASE_ODBC_TEST_HOOKS)
  target_compile_definitions(sqlsel_native PRIVATE X64BASE_TEST_CRASH_HOOKS=1)
endif()
target_link_libraries(sqlsel_native PUBLIC xbase memo xindex)
# DQ-0149 K4: the key check (src/cli/key_index.cpp) writes its key index with
# LMDB directly in the lmdb flavor, so the core needs LMDB's header too.
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  find_package(unofficial-lmdb CONFIG REQUIRED)
  # LMDB 1.0 cannot open the indexes DotTalk++ makes with 0.9 (vcpkg.json pins it).
  include(CheckCXXSourceCompiles)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)   # the header is enough, link nothing
  set(CMAKE_REQUIRED_LIBRARIES unofficial::lmdb::lmdb)
  check_cxx_source_compiles("#include <lmdb.h>
    static_assert(MDB_VERSION_MAJOR == 0 && MDB_VERSION_MINOR == 9);
    int probe() { return 0; }" X64BASE_ODBC_LMDB_IS_0_9)
  unset(CMAKE_REQUIRED_LIBRARIES)
  unset(CMAKE_TRY_COMPILE_TARGET_TYPE)
  if(NOT X64BASE_ODBC_LMDB_IS_0_9)
    message(FATAL_ERROR "The lmdb flavor needs LMDB 0.9, the version DotTalk++ makes its indexes with.")
  endif()
  target_link_libraries(sqlsel_native PRIVATE unofficial::lmdb::lmdb)
endif()
# AIF-203 L1: the shared session library (cmake/X64baseSession.cmake), the one
# x64base_sqld (AIF-196 J1) links too. It used to be this folder's
# odbc_session_spike.
include("${DOTTALK_ROOT}/cmake/X64baseSession.cmake")
x64base_add_session(x64base_session "${DOTTALK_ROOT}" sqlsel_native)
enable_testing()
add_executable(odbc_session_test tests/session_test.cpp)
target_link_libraries(odbc_session_test PRIVATE x64base_session)
add_test(NAME odbc_native_session_isolation COMMAND odbc_session_test)
add_executable(odbc_sqlsel_test tests/sqlsel_test.cpp)
target_link_libraries(odbc_sqlsel_test PRIVATE x64base_session)
add_test(NAME odbc_standalone_sqlsel COMMAND odbc_sqlsel_test)
# DQ-0084 B2a: native x64 BLOB (W) read, write and refusals over the session.
add_executable(odbc_blob_test tests/blob_test.cpp)
target_link_libraries(odbc_blob_test PRIVATE x64base_session)
add_test(NAME odbc_native_blob COMMAND odbc_blob_test)
# DQ-0466: UPDATE and DELETE that read a memo.
add_executable(odbc_memo_write_test tests/memo_write_test.cpp)
target_link_libraries(odbc_memo_write_test PRIVATE x64base_session)
add_test(NAME odbc_memo_write COMMAND odbc_memo_write_test)
# DQ-0477: a cached write table replaced by a VFP table is refused on reopen.
add_executable(odbc_session_reopen_format_test tests/session_reopen_format_test.cpp)
target_link_libraries(odbc_session_reopen_format_test PRIVATE x64base_session)
add_test(NAME odbc_session_reopen_format COMMAND odbc_session_reopen_format_test)
# WM-3e-2b: the commit and rollback bodies, linked and run with no shell.
add_executable(odbc_commit_core_test tests/commit_core_test.cpp)
target_link_libraries(odbc_commit_core_test PRIVATE x64base_session)
add_test(NAME odbc_commit_core COMMAND odbc_commit_core_test)
# WM-3e-3: SQL DML in caller-created contexts -- two connections, no shell.
add_executable(odbc_dml_context_test tests/dml_context_test.cpp)
target_link_libraries(odbc_dml_context_test PRIVATE x64base_session)
add_test(NAME odbc_dml_context COMMAND odbc_dml_context_test)
# DQ-0149 K4: a write that repeats a key is refused over the session too.
add_executable(odbc_keys_test tests/keys_test.cpp)
target_link_libraries(odbc_keys_test PRIVATE x64base_session)
add_test(NAME odbc_keys COMMAND odbc_keys_test)
if(X64BASE_ODBC_TEST_HOOKS)   # RD_S4 (AIF-184) needs the crash point
  target_compile_definitions(odbc_dml_context_test PRIVATE X64BASE_TEST_CRASH_HOOKS=1)
endif()
# AIF-201 U5b: result-set labels from the display catalog (SQL_DESC_LABEL).
add_executable(odbc_labels_test tests/labels_test.cpp)
target_link_libraries(odbc_labels_test PRIVATE x64base_session)
add_test(NAME odbc_result_labels COMMAND odbc_labels_test)
# AIF-203 L2: the driver's text boundary (src/odbc_text.hpp), on every platform.
add_executable(odbc_text_test tests/odbc_text_test.cpp)
add_test(NAME odbc_text_boundary COMMAND odbc_text_test)

# The driver. One source for both platforms since AIF-203 L2. File names
# (LX-f): x64base_odbc.dll / x64base_odbc_lmdb.dll on Windows,
# libx64base_odbc.so / libx64base_odbc_lmdb.so on Linux.
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set(_odbc_base x64base_odbc_lmdb)
else()
  set(_odbc_base x64base_odbc)
endif()
if(WIN32)
  set(X64BASE_ODBC_DLL_NAME ${_odbc_base}.dll)
else()
  set(X64BASE_ODBC_DLL_NAME lib${_odbc_base}.so)
endif()
configure_file(src/driver_version.hpp.in "${CMAKE_BINARY_DIR}/generated/x64base_odbc_version.hpp" @ONLY)
if(WIN32)
  configure_file(src/driver_version.rc.in "${CMAKE_BINARY_DIR}/generated/x64base_odbc_version.rc" @ONLY)
  add_library(x64base_odbc SHARED src/driver.cpp src/driver.def
    "${CMAKE_BINARY_DIR}/generated/x64base_odbc_version.rc")
else()
  # unixODBC: libodbc (the Driver Manager, for the test client) and libodbcinst
  # (SQLGetPrivateProfileStringW for DSN keys, the odbccp32 counterpart).
  find_path(X64BASE_UNIXODBC_INCLUDE sql.h PATH_SUFFIXES unixodbc)
  find_library(X64BASE_UNIXODBC_LIB odbc)
  find_library(X64BASE_UNIXODBC_INST_LIB odbcinst)
  if(NOT X64BASE_UNIXODBC_INCLUDE OR NOT X64BASE_UNIXODBC_LIB OR NOT X64BASE_UNIXODBC_INST_LIB)
    message(FATAL_ERROR "The Linux driver needs unixODBC development files (Debian/Ubuntu: apt install unixodbc-dev)")
  endif()
  # One export list (LX-f): driver.def is the source; the version script is
  # generated from its EXPORTS section, so the two cannot drift.
  # A changed export list reconfigures, or a new name would be missing here.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/driver.def")
  file(STRINGS src/driver.def _odbc_def_lines)
  set(_odbc_in_exports FALSE)
  set(_odbc_exports "")
  foreach(_line IN LISTS _odbc_def_lines)
    string(STRIP "${_line}" _line)
    if(_line STREQUAL "EXPORTS")
      set(_odbc_in_exports TRUE)
    elseif(_odbc_in_exports AND _line MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
      string(APPEND _odbc_exports "    ${_line};\n")
    endif()
  endforeach()
  set(_odbc_map "${CMAKE_BINARY_DIR}/generated/x64base_odbc.map")
  file(WRITE "${_odbc_map}" "X64BASE_ODBC {\n  global:\n${_odbc_exports}  local:\n    *;\n};\n")
  add_library(x64base_odbc SHARED src/driver.cpp)
  target_include_directories(x64base_odbc PRIVATE "${X64BASE_UNIXODBC_INCLUDE}")
  # -Bsymbolic: the driver calls its own entry points (SQLExecute runs
  # SQLExecDirectW). Without it ELF interposition binds those calls to the
  # Driver Manager's libodbc functions of the same name, which re-enter the
  # DM with a driver handle (measured: SIGSEGV in libodbc SQLExecDirectW).
  # Windows DLLs bind internal calls locally, so only Linux needs saying so.
  target_link_options(x64base_odbc PRIVATE "LINKER:--version-script=${_odbc_map}" "LINKER:--no-undefined" "LINKER:-Bsymbolic")
  set_property(TARGET x64base_odbc APPEND PROPERTY LINK_DEPENDS "${_odbc_map}")
endif()
# The lmdb flavor is its own file, so both can be installed side by side.
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set_target_properties(x64base_odbc PROPERTIES OUTPUT_NAME x64base_odbc_lmdb)
endif()
if(WIN32)
  target_link_libraries(x64base_odbc PRIVATE x64base_session odbccp32 legacy_stdio_definitions)   # WM-11: DSN keys (odbccp32 needs the legacy stdio)
else()
  target_link_libraries(x64base_odbc PRIVATE x64base_session "${X64BASE_UNIXODBC_INST_LIB}")
endif()
add_executable(odbc_connection_test tests/connection_test.cpp)
if(WIN32)
  target_link_libraries(odbc_connection_test PRIVATE odbc32 advapi32 x64base_session)
else()
  # Linux: the test registers the driver in a temporary ODBCSYSINI directory
  # (its own odbcinst.ini), never in /etc or the user's ~/.odbcinst.ini.
  target_include_directories(odbc_connection_test PRIVATE "${X64BASE_UNIXODBC_INCLUDE}")
  # xbase then memo again at the end: the test opens a DbArea itself, and GNU ld
  # is single-pass, so memo must follow the xbase objects that call it.
  target_link_libraries(odbc_connection_test PRIVATE "${X64BASE_UNIXODBC_LIB}" x64base_session xbase memo)
endif()
add_test(NAME odbc_driver_manager_connection COMMAND odbc_connection_test $<TARGET_FILE:x64base_odbc>)
set_tests_properties(odbc_driver_manager_connection PROPERTIES
  ENVIRONMENT "X64BASE_ODBC_TRACE=${CMAKE_BINARY_DIR}/odbc-driver-trace.log")
