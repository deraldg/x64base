# @dottalk.file v1
# subsystem: bindings
# layer: build
# owns: configure both Windows x64 ODBC driver flavors
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: cmake -S bindings/odbc -B build/odbc-check -A x64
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
  if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static-md" CACHE STRING "static libraries, dynamic CRT")
  endif()
endif()
project(x64base_odbc_spike LANGUAGES CXX)
# 64-bit only (SQLLEN/SQLULEN are 64-bit; ODBC-X86 is a separate open item).
# Windows builds everything; Linux (AIF-203) builds the session library and its
# tests until the driver is portable (L2) and has a unixODBC build (L3).
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "The x64base ODBC build requires a 64-bit target")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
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
set(X64BASE_ODBC_VERSION 0.3.6)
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
# WM-3e-2b: the commit and rollback bodies, linked and run with no shell.
add_executable(odbc_commit_core_test tests/commit_core_test.cpp)
target_link_libraries(odbc_commit_core_test PRIVATE x64base_session)
add_test(NAME odbc_commit_core COMMAND odbc_commit_core_test)
# WM-3e-3: SQL DML in caller-created contexts -- two connections, no shell.
add_executable(odbc_dml_context_test tests/dml_context_test.cpp)
target_link_libraries(odbc_dml_context_test PRIVATE x64base_session)
add_test(NAME odbc_dml_context COMMAND odbc_dml_context_test)
# AIF-201 U5b: result-set labels from the display catalog (SQL_DESC_LABEL).
add_executable(odbc_labels_test tests/labels_test.cpp)
target_link_libraries(odbc_labels_test PRIVATE x64base_session)
add_test(NAME odbc_result_labels COMMAND odbc_labels_test)
# AIF-203 L2: the driver's text boundary (src/odbc_text.hpp), on every platform.
add_executable(odbc_text_test tests/odbc_text_test.cpp)
add_test(NAME odbc_text_boundary COMMAND odbc_text_test)

# The driver itself is Windows-only until AIF-203 L3 (the unixODBC build; its
# source is portable since L2). On Linux this folder builds the session library and its
# tests above, and stops here.
if(NOT WIN32)
  message(STATUS "x64base ODBC: Linux build of x64base_session and its tests only; the driver arrives in AIF-203 L3")
  return()
endif()
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set(X64BASE_ODBC_DLL_NAME x64base_odbc_lmdb.dll)
else()
  set(X64BASE_ODBC_DLL_NAME x64base_odbc.dll)
endif()
configure_file(src/driver_version.hpp.in "${CMAKE_BINARY_DIR}/generated/x64base_odbc_version.hpp" @ONLY)
configure_file(src/driver_version.rc.in "${CMAKE_BINARY_DIR}/generated/x64base_odbc_version.rc" @ONLY)
add_library(x64base_odbc SHARED src/driver.cpp src/driver.def
  "${CMAKE_BINARY_DIR}/generated/x64base_odbc_version.rc")
# The lmdb flavor is its own file, so both can be installed side by side.
if(X64BASE_ODBC_FLAVOR STREQUAL "lmdb")
  set_target_properties(x64base_odbc PROPERTIES OUTPUT_NAME x64base_odbc_lmdb)
endif()
target_link_libraries(x64base_odbc PRIVATE x64base_session odbccp32 legacy_stdio_definitions)   # WM-11: DSN keys (odbccp32 needs the legacy stdio)
add_executable(odbc_connection_test tests/connection_test.cpp)
target_link_libraries(odbc_connection_test PRIVATE odbc32 advapi32 x64base_session)
add_test(NAME odbc_driver_manager_connection COMMAND odbc_connection_test $<TARGET_FILE:x64base_odbc>)
set_tests_properties(odbc_driver_manager_connection PROPERTIES
  ENVIRONMENT "X64BASE_ODBC_TRACE=${CMAKE_BINARY_DIR}/odbc-driver-trace.log")
